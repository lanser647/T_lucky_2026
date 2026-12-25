// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once

#include "esp_err.h"
#include "lvgl.h"

namespace t_lucky {

// 启动面板、触摸和 LVGL 任务，成功时返回显示句柄并写出触摸句柄。
lv_display_t *startDisplay(lv_indev_t *&touch_input);

/** Send the brightness command after any queued panel pixel transfers finish. */
bool setDisplayBrightness(uint8_t percent);
// 开屏时先唤醒面板，关屏时先等待像素传输结束。
esp_err_t setDisplayPower(bool on);

/** Reserve a contiguous DMA buffer for local animation updates. Pass nullptr to release it. */
void setDisplayAnimationRegion(const lv_area_t *area);

// 切换逻辑显示与触摸方向（0/1/2/3 对应 0°/90°/180°/270°），内部排空在途 DMA。
bool setDisplayRotation(uint8_t rotation);
uint8_t displayRotation();

}
