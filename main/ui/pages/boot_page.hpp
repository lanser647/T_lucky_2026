#pragma once

#include "lvgl.h"

namespace t_lucky {

// 仅在 LVGL 上下文调用。开机动画结束后触发回调并自行销毁。
class BootPage {
public:
  static lv_obj_t *create(void (*on_complete)());
  static bool isActive();
};

}
