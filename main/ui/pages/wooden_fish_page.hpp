#pragma once

#include "lvgl.h"

namespace t_lucky {

class WoodenFishPage {
public:
  static lv_obj_t *create();
  static void showCounts(uint32_t session, uint32_t total);
  static void showMode(uint8_t mode);
  static void showSound(bool enabled);
  static void animateKnock();
};

}
