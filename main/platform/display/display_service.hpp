// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once

#include "esp_err.h"
#include "lvgl.h"

namespace t_lucky {

lv_display_t *startDisplay(lv_indev_t *&touch_input);

/** Send the brightness command after any queued panel pixel transfers finish. */
void setDisplayBrightness(uint8_t percent);
esp_err_t setDisplayPower(bool on);

/** Reserve a contiguous DMA buffer for local animation updates. Pass nullptr to release it. */
void setDisplayAnimationRegion(const lv_area_t *area);


}
