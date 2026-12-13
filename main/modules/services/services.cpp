#include "modules/services/services.hpp"

#include "esp_log.h"

namespace t_lucky {

void services_init() {
  // TODO: 初始化 NVS，读取用户设置，缺少配置时使用默认值。
  ESP_LOGI("TL:Services", "services_init reserved, not implemented");
}

}
