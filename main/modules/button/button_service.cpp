// Sampling cadence and queue adapted from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
#include "modules/button/button_service.hpp"

#include <atomic>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "modules/log/log.hpp"
#include "modules/power/power_manager.hpp"
#include "platform/button/button_input.hpp"
#include "platform/power/power_service.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:Buttons";
QueueHandle_t events = nullptr;
std::atomic<uint32_t> generation{1};

void enqueue(ButtonId id, ButtonPress press, uint32_t stamp) {
  if (press == ButtonPress::NONE) return;
  const ButtonEvent event{id, press, stamp};
  if (!xQueueSend(events, &event, 0)) TL_LOGW("Button queue full, dropped %u", unsigned(id));
}

void hardwareTask(void *) {
  // 1. 两路 GPIO 各自消抖，PWR 只读 PMU 锁存事件
  ButtonInput input;
  if (input.init()) TL_LOGI("GPIO0 and GPIO18 ready");
  else TL_LOGE("GPIO input unavailable");
  uint32_t stamp = 0;
  uint64_t next_key_ms = 0;
  auto tick = xTaskGetTickCount();
  for (;;) {
    // 2. 覆盖层切换时作废在途事件，等旧按压释放
    const auto now_ms = uint64_t(esp_timer_get_time() / 1000);
    const uint32_t current = generation.load();
    const bool discard = current != stamp;
    if (discard) {
      stamp = current;
      input.waitRelease();
    }
    enqueue(ButtonId::Boot, input.sample(ButtonId::Boot, now_ms), stamp);
    enqueue(ButtonId::Key, input.sample(ButtonId::Key, now_ms), stamp);
    if ((discard || now_ms >= next_key_ms) && powerStage() == PowerStage::Idle) {
      next_key_ms = now_ms + 100;
      enqueue(ButtonId::Power, PowerService::instance().pollPowerKey(discard), stamp);
    }

    // 3. 复用硬件任务刷新快照，超期不连续补采
    sampleHardware(now_ms);
    if (!xTaskDelayUntil(&tick, pdMS_TO_TICKS(20))) tick = xTaskGetTickCount();
  }
}
}

bool button_init() {
  // 1. 先建队列，再启动常驻任务
  if (events) return true;
  events = xQueueCreate(8, sizeof(ButtonEvent));
  if (!events || xTaskCreate(hardwareTask, "hardware_task", 4096, nullptr, 4, nullptr) != pdPASS) {
    if (events) vQueueDelete(events);
    events = nullptr;
    TL_LOGE("Hardware task or button queue unavailable");
    return false;
  }

  // 2. 发布实际采用的资源参数
  TL_LOGI("hardware_task ready, 4096 B priority=4 queue=8");
  return true;
}

void discardButtons() { ++generation; }

bool takeButton(ButtonEvent &event) {
  while (events && xQueueReceive(events, &event, 0)) {
    if (event.generation == generation.load()) return true;
  }
  return false;
}
}
