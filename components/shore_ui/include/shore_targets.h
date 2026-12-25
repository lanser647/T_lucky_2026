// SPDX-License-Identifier: MIT
#pragma once
#include <stddef.h>
#include "shore_ui.h"
#include "shore_timewheel.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Stable byte IDs for the initial press. A target can handle more than
 * one gesture. State, movement and timing still determine the outcome. */
typedef enum {
    SHORE_TARGET_NONE = 0,
    SHORE_TARGET_BAY = 1,
    SHORE_TARGET_PLAY = 2,
    SHORE_TARGET_SPEED = 3,
    SHORE_TARGET_SCENE = 4,
    SHORE_TARGET_STATS = 5,
    SHORE_TARGET_WAKE = 6,
    SHORE_TARGET_TIDE = 7,
    SHORE_TARGET_POWER = 8,
    SHORE_TARGET_BRIGHTNESS = 9,
    SHORE_TARGET_KELVIN = 10,
    SHORE_TARGET_NIGHT = 11,
    SHORE_TARGET_READ = 12,
    SHORE_TARGET_DAY = 13,
    SHORE_TARGET_PREVIOUS = 14,
    SHORE_TARGET_OVERVIEW = 15,
    SHORE_TARGET_NEXT = 16,
    SHORE_TARGET_GRAPH = 17,
    SHORE_TARGET_LATEST = 18,
    SHORE_TARGET_HOUR = 19,
    SHORE_TARGET_MINUTE = 20,
    SHORE_TARGET_CANCEL = 21,
    SHORE_TARGET_ACCEPT = 22,
    SHORE_TARGET_THEME,
    SHORE_TARGET_NOW
} shore_target_t;

/* Run after LVGL layout, on the UI thread or under its lock.
 * Local logical coordinates, no calibration, external clipping or overlays.
 * Writes one full row, one byte per pixel. Returns the width or 0 without
 * writing on invalid input, insufficient capacity or unsupported layout.
 * No input events or heap allocation. The coast includes its visible wheel. */
size_t shore_target_row(const shore_ui_t *s, int y, uint8_t *row, size_t capacity);
size_t shore_timewheel_target_row(const shore_timewheel_t *s, int y, uint8_t *row, size_t capacity);

#ifdef __cplusplus
}
#endif
