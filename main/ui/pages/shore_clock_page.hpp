#pragma once

namespace t_lucky {

// 仅在 LVGL 上下文调用。屏幕常驻，离页与临时遮挡分开处理。
class ShoreClockPage {
public:
  static void open();
  static bool isActive();
  static void pause(const char *reason);
  static void resume();
  static void syncTime();
};

}
