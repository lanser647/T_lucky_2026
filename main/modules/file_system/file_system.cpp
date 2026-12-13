#include "modules/file_system/file_system.hpp"

#include "esp_log.h"

namespace t_lucky {

void file_system_init() {
  // TODO: 由 platform 层调用 bsp_sdcard_mount()，通过 SDMMC 将 TF 卡的 FAT 文件系统挂载到 /sdcard。
  // 禁止自动格式化，缺卡或挂载失败时继续运行离线时钟。
  ESP_LOGI("TL:FileSystem", "file_system_init reserved, not implemented");
}

}
