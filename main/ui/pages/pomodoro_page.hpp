#pragma once

#include "apps/pomodoro/pomodoro_timer.hpp"
#include "lvgl.h"

namespace t_lucky {

class PomodoroPage {
public:
  static bool toggleIfOpen();
  static bool back();
  static lv_obj_t *create();
  static void refresh(const PomodoroTimer &timer);
  static void refreshItems();
  static void refreshStats();
};

}
