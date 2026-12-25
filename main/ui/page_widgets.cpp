//界面通用控件的实现文件，供各页面复用

#include "ui/page_widgets.hpp"

#include <cstring>

#include "modules/audio/sound_service.hpp"
#include "modules/display/display.hpp"
#include "ui/ui.hpp"
#include "ui/assets/fonts/ui_fonts.h"

namespace t_lucky {
namespace {

constexpr int32_t tTapTolerancePx = 16;

void onBackClicked(lv_event_t *) {
  navigateBack();
}

void onButtonEvent(lv_event_t *event) {
  // 1. 单触摸设备一次只有一个按压目标，每次按下重新记录起点
  static lv_point_t start{};
  static bool cancelled = false;
  auto *touch = lv_event_get_indev(event);
  if (!touch) {
    lv_event_stop_processing(event);
    return;
  }
  lv_point_t point;
  lv_indev_get_point(touch, &point);
  const auto code = lv_event_get_code(event);
  if (code == LV_EVENT_PRESSED) {
    start = point;
    cancelled = false;
    return;
  }

  // 2. 慢拖可能达不到手势速度。离开按钮或偏移过大就取消点击，仍允许继续滑动。
  auto *button = lv_event_get_current_target_obj(event);
  if (cancelled || lv_obj_has_state(button, LV_STATE_DISABLED) ||
      !lv_obj_hit_test(button, &point) || LV_ABS(point.x - start.x) > tTapTolerancePx ||
      LV_ABS(point.y - start.y) > tTapTolerancePx) {
    cancelled = true;
    lv_obj_remove_state(button, LV_STATE_PRESSED);
    lv_event_stop_processing(event);
    return;
  }

  // 3. 先发音效请求，后续业务回调可能删除整屏
  if (code == LV_EVENT_CLICKED) {
    SoundService::instance().play(SoundEffect::Click);
  }
}

}

bool bindButtonClick(lv_obj_t *button, lv_event_cb_t on_click, void *context) {
  // 锁定按下目标，避免拖进木鱼区域产生新的 PRESSED。
  lv_obj_add_flag(button, LV_OBJ_FLAG_PRESS_LOCK);
  return lv_obj_add_event_cb(button, onButtonEvent, LV_EVENT_PRESSED, nullptr) &&
         lv_obj_add_event_cb(button, onButtonEvent, LV_EVENT_PRESSING, nullptr) &&
         lv_obj_add_event_cb(button, onButtonEvent, LV_EVENT_CLICKED, nullptr) &&
         lv_obj_add_event_cb(button, on_click, LV_EVENT_CLICKED, context);
}

lv_obj_t *createAppScreen(const char *title, lv_event_cb_t on_delete) {
  // 1. 在六宫格所在显示器上创建独立屏，不继承一级手势
  auto *previous = lv_display_get_default();
  lv_display_set_default(getDisplayHandles().display);
  auto *screen = lv_obj_create(nullptr);
  lv_display_set_default(previous);
  if (!screen) {
    return nullptr;
  }
  const auto &theme = currentTheme();
  styleSurface(screen, theme.bg, 0);
  lv_obj_add_flag(screen, LV_OBJ_FLAG_PRESS_LOCK);

  // 2. 沿用设置页的导航位置，失败时不切屏
  auto *back = createAction(screen, "返回", 90, 48, onBackClicked);
  auto *heading = createLabel(screen, title, &ui_zh_20, theme.text);
  if (!back || !heading || !lv_obj_add_event_cb(screen, on_delete, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(screen);
    return nullptr;
  }
  lv_obj_set_pos(back, 24, 24);
  lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 48 - ui_zh_20.line_height / 2);
  return screen;
}

lv_obj_t *createScrollList(lv_obj_t *parent) {
  // 1. 标题栏留在滚动区域外
  const auto &theme = currentTheme();
  auto *list = lv_obj_create(parent);
  if (!list) return nullptr;
  styleSurface(list, theme.bg, 0);
  lv_obj_set_pos(list, 24, 86);
  lv_obj_set_size(list, 432, 386);

  // 2. 只接受纵向滚动，保留惯性和边界回弹
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLL_MOMENTUM);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
  lv_obj_set_style_bg_color(list, lv_color_hex(theme.button_pressed), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(list, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
  return list;
}

lv_obj_t *createCard(lv_obj_t *parent, int y, int height) {
  auto *card = lv_obj_create(parent);
  if (!card) return nullptr;
  styleSurface(card, currentTheme().card, 22);
  lv_obj_set_size(card, 420, height);
  lv_obj_align(card, LV_ALIGN_TOP_MID, 0, y);
  return card;
}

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
  const auto &theme = currentTheme();
  auto *button = lv_button_create(parent);
  if (!button) {
    return nullptr;
  }
  styleSurface(button, theme.button, 22);
  lv_obj_set_size(button, width, height);
  lv_obj_set_style_bg_color(button, lv_color_hex(theme.button_pressed), LV_STATE_PRESSED);

  // 2. 绑定点击动作，标签和回调随按钮一起释放
  auto *label = createLabel(button, text, &ui_zh_20, theme.text);
  if (!label || !bindButtonClick(button, on_click)) {
    lv_obj_delete(button);
    return nullptr;
  }
  lv_obj_center(label);
  return button;
}

void setLabelText(lv_obj_t *label, const char *text) {
  if (std::strcmp(lv_label_get_text(label), text) != 0) {
    lv_label_set_text(label, text);
  }
}

lv_obj_t *createTimeRoller(lv_obj_t *parent, bool hours, unsigned value, lv_event_cb_t on_change) {
  // 1. 用定长缓冲生成两位数字，roller 内部复制选项
  char options[180];
  const unsigned count = hours ? 24 : 60;
  for (unsigned i = 0; i < count; ++i) {
    options[3 * i] = '0' + i / 10;
    options[3 * i + 1] = '0' + i % 10;
    options[3 * i + 2] = i + 1 == count ? '\0' : '\n';
  }

  // 2. 单独处理纵向输入，选中行加深
  const auto &theme = currentTheme();
  auto *roller = lv_roller_create(parent);
  if (!roller) {
    return nullptr;
  }
  styleSurface(roller, theme.card, 20);
  lv_obj_remove_flag(roller, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_flag(roller, LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_set_style_text_font(roller, &clock_digits_36, 0);
  lv_obj_set_style_text_align(roller, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_line_space(roller, 22, 0);
  lv_obj_set_style_text_color(roller, lv_color_hex(theme.roller_dim), 0);
  lv_obj_set_style_text_color(roller, lv_color_hex(theme.text), LV_PART_SELECTED);
  lv_obj_set_style_bg_color(roller, lv_color_hex(theme.button), LV_PART_SELECTED);
  lv_obj_set_style_bg_opa(roller, LV_OPA_COVER, LV_PART_SELECTED);
  lv_obj_set_style_radius(roller, 14, LV_PART_SELECTED);
  lv_roller_set_options(roller, options, LV_ROLLER_MODE_NORMAL);
  lv_obj_set_width(roller, 108);
  lv_roller_set_visible_row_count(roller, 3);
  lv_roller_set_selected(roller, value, LV_ANIM_OFF);
  return lv_obj_add_event_cb(roller, on_change, LV_EVENT_VALUE_CHANGED, nullptr) ? roller : nullptr;
}

}
