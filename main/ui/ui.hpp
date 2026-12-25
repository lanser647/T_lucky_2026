#pragma once

#include "esp_err.h"

namespace t_lucky {

// 在 display_init() 成功后调用一次，内部管理 LVGL 锁。
esp_err_t ui_init();

// 仅供 LVGL 上下文返回已创建的一级页面或刷新常驻桌面主题。
void navigateBack(bool home = false);
void openShortcutApp();
void refreshHome();
void refreshDesktopTheme();
void showClockPage();
void showFeaturePage();

}
