// SPDX-License-Identifier: MIT
#pragma once
#include "shore_ui.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct shore_timewheel shore_timewheel_t;
typedef struct {
    shore_shape_t shape;
    shore_theme_t theme;
    uint16_t minute; /* 24-hour time, 0..1439 */
    uint8_t step;    /* minute divisor of 60, 1..30; minute must align */
} shore_timewheel_config_t;
#define SHORE_TIMEWHEEL_DEFAULT {SHORE_RECT, SHORE_DEEP, 450, 1}

/* The parent owns the widget. Use the LVGL thread or your port lock.
 * Hours and minutes wrap independently. User edits send VALUE_CHANGED;
 * the check and cross send READY and CANCEL. A standalone wheel stays
 * visible until its owner takes action. Programmatic updates are silent. */
shore_timewheel_t *shore_timewheel_create(lv_obj_t *parent, const shore_timewheel_config_t *config);
lv_obj_t *shore_timewheel_object(shore_timewheel_t *wheel);
bool shore_timewheel_read(const shore_timewheel_t *wheel, shore_timewheel_config_t *out);
bool shore_timewheel_configure(shore_timewheel_t *wheel, const shore_timewheel_config_t *config);
bool shore_timewheel_set(shore_timewheel_t *wheel, unsigned minute);
void shore_timewheel_cancel_touch(shore_timewheel_t *wheel);

/* Widget-local logical pixels. tap the digit at y +/- pitch to step.
 * On taller screens two extra rows are available. */
typedef struct {
    lv_point_t hour, minute, cancel, accept;
    int pitch, rows;
    bool minute_focus;
} shore_timewheel_geometry_t;
bool shore_timewheel_geometry(const shore_timewheel_t *wheel, shore_timewheel_geometry_t *out);

/* Coast integration. Long-press playback speed or call shore_edit_time().
 * The borrowed editor lives under the coast and is returned only while
 * open. Confirm pauses at the chosen minute, cancel restores playback. */
bool shore_edit_time(shore_ui_t *ui);
shore_timewheel_t *shore_time_editor(shore_ui_t *ui);
bool shore_finish_time(shore_ui_t *ui, bool accept);

#ifdef __cplusplus
}
#endif
