#include "apps/settings/settings_app.hpp"

#include "modules/log/log.hpp"
#include "modules/display/display.hpp"
#include "ui/pages/settings_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:SettingsApp";

}

void SettingsApp::open() {
  // 1. 在六宫格所在的显示设备上创建设置屏
  auto *previous = lv_display_get_default();
  lv_display_set_default(getDisplayHandles().display);
  auto *screen = SettingsPage::create();
  lv_display_set_default(previous);

  // 2. 成功后再离开六宫格
  if (!screen) {
    TL_LOGE("Cannot create settings page");
    return;
  }
  lv_screen_load(screen);
  TL_LOGI("Settings opened");
}

}
