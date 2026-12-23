//界面通用控件的实现文件，供各页面复用

#include "ui/page_widgets.hpp"

#include "ui/assets/fonts/ui_fonts.h"

namespace t_lucky {

void styleSurface(lv_obj_t *object, uint32_t color, int32_t radius) {
  lv_obj_remove_style_all(object);
  lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(object, radius, 0);
  lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t *createLabel(lv_obj_t *parent, const char *text, const lv_font_t *font,
                      uint32_t color) {
  // 1. 创建标签
  auto *label = lv_label_create(parent);
  if (!label) {
    return nullptr;
  }

  // 2. 借用常驻文本，设置字体和颜色
  lv_label_set_text_static(label, text);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
  return label;
}

lv_obj_t *createAction(lv_obj_t *parent, const char *text, int32_t width, int32_t height,
                       lv_event_cb_t on_click) {
  // 1. 创建按钮并设置按压颜色
  auto *button = lv_button_create(parent);
  if (!button) {
    return nullptr;
  }
  styleSurface(button, tButtonColor, 22);
  lv_obj_set_size(button, width, height);
  lv_obj_set_style_bg_color(button, lv_color_hex(tButtonPressedColor), LV_STATE_PRESSED);
  lv_obj_remove_flag(button, LV_OBJ_FLAG_PRESS_LOCK);

  // 2. 绑定点击动作，标签和回调随按钮一起释放
  auto *label = createLabel(button, text, &ui_zh_20, tTextColor);
  if (!label || !lv_obj_add_event_cb(button, on_click, LV_EVENT_CLICKED, nullptr)) {
    lv_obj_delete(button);
    return nullptr;
  }
  lv_obj_center(label);
  return button;
}

}
