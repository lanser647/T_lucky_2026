#include "modules/hardware/hardware.hpp"

#include "esp_log.h"

namespace t_lucky {

void hardware_init() {
  // TODO: 复用触摸已初始化的 I²C 总线，接入 RTC、PMU 和可选的 IMU，配置 GPIO 按键。
  ESP_LOGI("TL:Hardware", "hardware_init reserved, not implemented");
}

}
