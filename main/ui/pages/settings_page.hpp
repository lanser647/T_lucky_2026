#pragma once

#include "lvgl.h"

namespace t_lucky {

class SettingsPage {
public:
  static bool back();
  static lv_obj_t *create();
};

}
