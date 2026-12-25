#pragma once

#include "lvgl.h"

namespace t_lucky {

bool createClockCard(lv_obj_t *page);
void refreshClock();
void applyClockTheme();

}
