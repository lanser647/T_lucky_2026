#pragma once

namespace t_lucky {

// 仅在 LVGL 上下文调用。开机生日祝福独立屏，由用户手动退出。
class BlessingPage {
public:
  static bool open();
  static bool isActive();
  static void close();
};

}
