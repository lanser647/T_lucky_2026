#include "esp_err.h"
#include "modules/log/log.hpp"
#include "modules/services/services.hpp"
#include "modules/display/display.hpp"
#include "modules/hardware/hardware.hpp"
#include "modules/file_system/file_system.hpp"
#include "modules/audio/audio.hpp"
#include "modules/system/system.hpp"
#include "ui/ui.hpp"

namespace {

constexpr const char *tTag = "TL:Main";

}

extern "C" void app_main(void) {
  t_lucky::log_init();
  TL_LOGI("System startup");

  // 1. 初始化基础服务
  t_lucky::services_init();

  // 2. 初始化显示和触摸，失败则停止启动
  const auto display_result = t_lucky::display_init();
  if (display_result != ESP_OK) {
    TL_LOGE("Display startup failed: %s", esp_err_to_name(display_result));
    return;
  }

  // 3. 接入 RTC 和音效，恢复系统时间并启动闹钟服务
  t_lucky::hardware_init();
  t_lucky::file_system_init();
  t_lucky::audio_init();
  t_lucky::system_init();

  // 4. 创建两页 UI，加载时钟首页并启动全局提醒
  const auto ui_result = t_lucky::ui_init();
  if (ui_result != ESP_OK) {
    TL_LOGE("UI startup failed: %s", esp_err_to_name(ui_result));
    return;
  }
  TL_LOGI("System startup completed");
}
