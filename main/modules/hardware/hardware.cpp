#include "modules/hardware/hardware.hpp"

#include "bsp/esp-bsp.h"
#include "modules/log/log.hpp"
#include "platform/rtc/clock_service.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Hardware";

}

void hardware_init() {
  // 借用 bsp_touch_new 已建立的总线，RTC 缺席时仍允许显示和触摸。
  if (ClockService::instance().init(bsp_i2c_get_handle())) {
    TL_LOGI("RTC attached");
  }
}

}
