#pragma once

#include <atomic>
#include <mutex>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "modules/alarm/alarm_scheduler.hpp"

namespace t_lucky {

struct AlarmSnapshot {
  AlarmList list;
  bool ready = false;
  bool saved = true;
};

class AlarmService {
public:
  static AlarmService &instance();
  void init();
  AlarmSnapshot snapshot();
  // index 等于 count 时新增，编辑仅在保存时提交。
  bool save(unsigned index, Alarm alarm);
  bool enable(unsigned index, bool enabled);
  bool remove(unsigned index);
  void preparePowerOff(bool pause);
  bool isParked() const { return parked_; }
  bool takeRing(AlarmTone &tone) {
    const uint8_t mask = ring_pending_.exchange(0);
    if (!mask) {
      return false;
    }
    tone = (mask & 2U) ? AlarmTone::Energetic : AlarmTone::Gentle;
    return true;
  }

private:
  AlarmService() = default;
  static void alarmTask(void *context);
  static void onInterrupt(void *context);
  static void onClockChanged(bool success);
  void changed(uint32_t now);
  bool persist();
  TickType_t schedule(uint32_t events);
  uint32_t settle(uint32_t now, uint32_t due);

  // 配置锁内只复制或计算，不调用 I²C、NVS、LVGL。
  std::mutex mutex_;
  AlarmList list_{};
  bool dirty_ = false;
  bool saved_ = true;
  uint32_t edited_at_ = 0;
  std::atomic<bool> pause_{false};
  std::atomic<bool> parked_{false};
  std::atomic<bool> ready_{false};
  std::atomic<uint8_t> ring_pending_{0};
  TaskHandle_t task_ = nullptr;

  // 下列调度状态由 RTC 事务锁保护，校时回调也持有这把锁。
  uint32_t target_ = 0;
  bool startup_ = true;
  bool sync_failed_ = false;
};

void alarm_init();

}
