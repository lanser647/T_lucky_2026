#include "modules/system/system.hpp"

#include "esp_log.h"

namespace t_lucky {

void system_init() {
  // TODO: 接入硬件监控、空闲管理、计时提醒和按需扫码校时。
  // 后台任务需等 UI 就绪后再向页面发送更新。
  ESP_LOGI("TL:System", "system_init reserved, not implemented");
}

}
