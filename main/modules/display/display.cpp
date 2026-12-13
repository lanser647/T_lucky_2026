#include "modules/display/display.hpp"

#include "platform/display/display_service.hpp"

namespace t_lucky {
namespace {

DisplayHandles handles{};

}

esp_err_t display_init() {
  // 1. 拦截重复初始化
  if (handles.display) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 初始化屏幕、触摸和 LVGL，检查两个句柄
  lv_indev_t *touch = nullptr;
  auto *display = startDisplay(touch);
  if (!display || !touch) {
    return ESP_FAIL;
  }

  // 3. 保存显示和触摸句柄，供 ui_init() 使用
  handles = {display, touch};
  return ESP_OK;
}

//sq：ui_init() 通过 getDisplayHandles() 取出句柄
const DisplayHandles &getDisplayHandles() {
  return handles;
}

}
