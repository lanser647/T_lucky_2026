#pragma once

#include "lvgl.h"
#include "modules/alarm/alarm_scheduler.hpp"

namespace t_lucky {

class AlarmEditPage {
public:
  static bool cancel();
  static bool open(lv_obj_t *parent, unsigned index, const Alarm &alarm, bool add);
  static void refresh(uint32_t now);
};

}
