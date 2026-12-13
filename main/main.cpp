#include "esp_err.h"
#include "esp_log.h"
#include "modules/services/services.hpp"
#include "modules/display/display.hpp"
#include "modules/hardware/hardware.hpp"
#include "modules/file_system/file_system.hpp"
#include "modules/audio/audio.hpp"
#include "modules/system/system.hpp"
#include "ui/ui.hpp"

extern "C" void app_main(void) {
  // 1. 预留基础服务入口
  t_lucky::services_init();

  // 2. 初始化显示和触摸，失败则停止启动
  const auto display_result = t_lucky::display_init();
  if (display_result != ESP_OK) {
    ESP_LOGE("TL:Main", "Display startup failed: %s", esp_err_to_name(display_result));
    return;
  }

  // 3. 依次调用硬件、文件系统和音频预留入口，再启动系统监控
  t_lucky::hardware_init();
  t_lucky::file_system_init();
  t_lucky::audio_init();
  t_lucky::system_init();

  // 4. 创建两页 UI 并加载时钟首页
  const auto ui_result = t_lucky::ui_init();
  if (ui_result != ESP_OK) {
    ESP_LOGE("TL:Main", "UI startup failed: %s", esp_err_to_name(ui_result));
    return;
  }
  
  ESP_LOGI("Main", "System startup completed");
}
