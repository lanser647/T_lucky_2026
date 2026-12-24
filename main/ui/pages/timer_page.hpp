#pragma once

#include "apps/timer/countdown_timer.hpp"
#include "lvgl.h"

namespace t_lucky {

class TimerPage {
public:
  static bool toggleIfOpen();
  static void setVisible(bool visible);
  static lv_obj_t *create(uint32_t seconds);
  static void refresh(const Stopwatch &watch, const CountdownTimer &countdown, uint64_t now_ms);
};

}
