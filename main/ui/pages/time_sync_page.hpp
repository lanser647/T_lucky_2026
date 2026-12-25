#pragma once

#include "lvgl.h"

namespace t_lucky {

class TimeSyncPage {
public:
  static bool leave(bool home);
  static bool showingQr();
  static bool open(lv_obj_t *parent, void (*on_items_updated)() = nullptr);
};

}
