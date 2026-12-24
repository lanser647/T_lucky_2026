#pragma once

#include "lvgl.h"
#include "modules/alarm/alarm_service.hpp"

namespace t_lucky {

class AlarmPage {
public:
  static lv_obj_t *create();
  static void refresh(const AlarmSnapshot &snapshot, uint32_t now);
  static bool edit(unsigned index, const Alarm &alarm, bool add);
  static void showDistance(lv_obj_t *label, uint32_t now, uint32_t target);
};

}
