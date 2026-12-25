// SPDX-License-Identifier: MIT
#pragma once
#include "shore_timewheel.h"

#ifdef __cplusplus
extern "C" {
#endif
/* Four RGB888 colors. The high byte must be zero. */
typedef struct {
    uint32_t panel, text, accent, marker;
} shore_palette_t;
#define SHORE_PALETTE_DEFAULT {0x10182e, 0xf3f4ff, 0x94dfff, 0xffb678}
bool shore_palette_valid(const shore_palette_t *palette);

/* Per-instance overlays. Pass NULL as palette to restore the current built-in
 * theme. The colors are copied. Invalid arguments leave the object unchanged.
 * Run on the LVGL thread or under the port lock. No user events are sent. */
bool shore_ui_palette(shore_ui_t *ui, const shore_palette_t *palette);
bool shore_timeline_palette(shore_timeline_t *timeline, const shore_palette_t *palette);
bool shore_timewheel_palette(shore_timewheel_t *wheel, const shore_palette_t *palette);

#ifdef __cplusplus
}
#endif
