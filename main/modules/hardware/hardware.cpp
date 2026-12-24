#include "modules/hardware/hardware.hpp"
#include "modules/button/button_service.hpp"

#include "bsp/esp-bsp.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "modules/log/log.hpp"
#include "platform/rtc/clock_service.hpp"

namespace t_lucky {
namespace {

DeviceInfo info{};
constexpr const char *tTag = "TL:Hardware";

}

DeviceInfo deviceInfo() {
  auto result = info;
  result.rtc_valid = ClockService::instance().lastReadValid();
  return result;
}

void hardware_init() {
  // 1. 容量只在启动查询一次，零值表示不可用
  uint32_t bytes = 0;
  if (esp_flash_get_physical_size(nullptr, &bytes) == ESP_OK) info.flash_mb = bytes >> 20;
  info.psram_mb = esp_psram_get_size() >> 20;

  // 2. 借用 bsp_touch_new 已建立的总线，RTC 缺席时仍允许显示和触摸。
  if (ClockService::instance().init(bsp_i2c_get_handle())) {
    TL_LOGI("RTC attached");
  }

  // 3. 复用共享总线，后续 PMU 和 IMU 均由硬件任务访问。
  button_init();
}

}
