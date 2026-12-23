#include "modules/services/services.hpp"

#include "modules/log/log.hpp"
#include "nvs_flash.h"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Services";

}

void services_init() {
  // 仅供 PHY 等基础功能使用，失败时保留用户数据，离线时钟继续启动。
  const auto result = nvs_flash_init();
  if (result != ESP_OK) {
    TL_LOGW("NVS unavailable: %s", esp_err_to_name(result));
  } else {
    TL_LOGI("NVS ready");
  }
}

}
