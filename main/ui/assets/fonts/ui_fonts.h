#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// 字体和位图随固件常驻，页面只借用地址。
LV_FONT_DECLARE(ui_zh_20);
LV_FONT_DECLARE(ui_zh_28);
LV_FONT_DECLARE(ui_study_zh_20);
LV_FONT_DECLARE(clock_digits_36);
LV_FONT_DECLARE(clock_digits_48);
LV_FONT_DECLARE(clock_digits_76);

#ifdef __cplusplus
}
#endif
