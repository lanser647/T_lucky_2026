#include "modules/services/services.hpp"

#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "nvs_flash.h"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Services";

}

void services_init() {
  // 1. 初始化一次，失败保留原分区，配置沿用 RAM 默认值
  const auto result = nvs_flash_init();
  if (result != ESP_OK) {
    TL_LOGW("NVS unavailable: %s", esp_err_to_name(result));
    return;
  }

  // 2. 在显示和音频启动前加载偏好
  TL_LOGI("NVS ready");
  StorageNvs::instance().load();
}

}
