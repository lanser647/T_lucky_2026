#include "modules/file_system/file_system.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:FileSystem";

}

void file_system_init() {
  // TODO: 由 platform 层调用 bsp_sdcard_mount()，通过 SDMMC 将 TF 卡的 FAT 文件系统挂载到 /sdcard。
  // 禁止自动格式化，缺卡或挂载失败时继续运行离线时钟。
  TL_LOGI("file_system_init reserved, not implemented");
}

}
