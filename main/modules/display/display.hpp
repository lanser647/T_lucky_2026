#pragma once

#include "esp_err.h"
#include "lvgl.h"

namespace t_lucky {

// 成对保存 LVGL 显示设备和对应的触摸输入设备。
struct DisplayHandles {
  lv_display_t *display;
  lv_indev_t *touch;
};

// 启动显示平台，两个句柄均有效后才对外提供。
esp_err_t display_init();

// 只读借用，display_init() 成功前两个句柄均为空。
const DisplayHandles &getDisplayHandles();

}
