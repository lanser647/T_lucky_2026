#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr bool tNetworkDebug = true; // 编译期网络调试开关

}

void log_init() {
  // 仅放开校时相关标签，其他模块和第三方组件沿用 IDF 默认等级。
  if constexpr (tNetworkDebug) {
    esp_log_level_set("TL:Wifi", ESP_LOG_DEBUG);
    esp_log_level_set("TL:HTTP", ESP_LOG_DEBUG);
    esp_log_level_set("TL:DNS", ESP_LOG_DEBUG);
    esp_log_level_set("TL:TimeSync", ESP_LOG_DEBUG);
  }
}

}
