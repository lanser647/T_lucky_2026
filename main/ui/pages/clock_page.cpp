#include "ui/pages/clock_page.hpp"

#include <cstdio>
#include "ui/pages/shore_clock_page.hpp"
#include "modules/power/power_manager.hpp"
#include "modules/time/time_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

struct ClockView {
  lv_obj_t *card;
  lv_obj_t *time;
  lv_obj_t *date;
  lv_obj_t *body;
  lv_obj_t *tip;
  lv_obj_t *fill;
  lv_obj_t *indicator;
  lv_obj_t *charge;
  lv_obj_t *usb;
  lv_obj_t *percent;
  BatteryIcon icon;
  int value;
};
ClockView view{};

void onShore(lv_event_t *) {
  ShoreClockPage::open();
}

lv_obj_t *shape(lv_obj_t *parent, int width, int height, int radius, uint32_t color) {
  auto *obj = lv_obj_create(parent);
  if (!obj) return nullptr;
  styleSurface(obj, color, radius);
  lv_obj_set_size(obj, width, height);
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  return obj;
}

void refreshBattery() {
  // 1. 电量未知时不参与宽度计算，不把无电池当成满电
  const auto status = batterySnapshot();
  const auto icon = batteryIcon(status);
  if (view.icon == icon && view.value == status.percent) return;
  view.icon = icon;
  view.value = status.percent;
  const bool usb = icon == BatteryIcon::Usb;
  const bool charging = icon == BatteryIcon::Charging;
  const bool known = !usb && icon != BatteryIcon::Unknown;
  const uint32_t pink_colors[] = {0xBDAEB1, 0xAC7D88, 0xD86672, 0xD69B69, 0xAC7D88, 0x80A792};
  const uint32_t huang_colors[] = {0x9B7780, 0xD4A3A8, 0xE26D78, 0xE0A974, 0xD4A3A8, 0x8CC1A5};
  const auto *colors = isHuangTheme() ? huang_colors : pink_colors;
  const auto color = lv_color_hex(colors[unsigned(icon)]);

  // 2. 图标和文本按总宽度居中，端子独立绘制
  lv_obj_set_flag(view.indicator, LV_OBJ_FLAG_HIDDEN, usb);
  lv_obj_set_style_border_color(view.body, color, 0);
  lv_obj_set_style_bg_color(view.tip, color, 0);
  lv_obj_set_style_bg_color(view.fill, color, 0);
  lv_obj_set_flag(view.fill, LV_OBJ_FLAG_HIDDEN, !known || !status.percent);
  if (known) lv_obj_set_width(view.fill, LV_MAX(1, (24 * status.percent + 50) / 100));
  lv_obj_set_flag(view.charge, LV_OBJ_FLAG_HIDDEN, !charging);
  lv_obj_set_flag(view.usb, LV_OBJ_FLAG_HIDDEN, !usb);
  if (usb) lv_obj_set_style_text_color(view.usb, color, 0);
  lv_obj_set_style_text_font(view.percent, usb ? &ui_zh_20 : &lv_font_montserrat_18, 0);
  if (usb) setLabelText(view.percent, "USB供电");
  else if (!known) setLabelText(view.percent, "--%");
  else lv_label_set_text_fmt(view.percent, "%d%%", status.percent);
}

bool createBattery(lv_obj_t *card) {
  // 1. 只让可见图标参与横向排列，背景透明以承接半透明时钟卡片
  const auto &theme = currentTheme();
  auto *row = shape(card, 230, 38, 0, theme.card);
  if (!row) return false;
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_align(row, LV_ALIGN_CENTER, 0, 66);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, 8, 0);
  view.indicator = shape(row, 34, 16, 0, theme.card);
  view.usb = createLabel(row, "", &lv_font_montserrat_18, theme.accent_soft);
  view.percent = createLabel(row, "--%", &lv_font_montserrat_18, theme.accent_soft);
  if (!view.indicator || !view.usb || !view.percent) return false;
  lv_obj_set_style_bg_opa(view.indicator, LV_OPA_TRANSP, 0);
  lv_label_set_text_static(view.usb, LV_SYMBOL_USB);

  // 2. 圆角外框扣除两侧边框和 1 px 留白，内部 24 × 10
  view.body = shape(view.indicator, 30, 16, 5, theme.card);
  view.tip = shape(view.indicator, 3, 7, 2, theme.accent_soft);
  if (!view.body || !view.tip) return false;
  lv_obj_set_style_bg_opa(view.body, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(view.body, 2, 0);
  lv_obj_align(view.tip, LV_ALIGN_RIGHT_MID, 0, 0);
  view.fill = shape(view.body, 24, 10, 2, theme.accent_soft);
  if (!view.fill) return false;
  lv_obj_align(view.fill, LV_ALIGN_LEFT_MID, 1, 0);

  // 3. 闪电覆盖填充，向左偏移 2 px 对准 30 px 宽的主体中心
  view.charge = createLabel(view.indicator, LV_SYMBOL_CHARGE, &lv_font_montserrat_12, 0x123D32);
  if (!view.charge) return false;
  lv_obj_align(view.charge, LV_ALIGN_CENTER, -2, 0);
  view.value = -2;
  return true;
}
}

void applyClockTheme() {
  if (!view.card) return;
  const auto &theme = currentTheme();
  const bool huang = isHuangTheme();
  lv_obj_set_style_bg_color(view.card, lv_color_hex(theme.card), 0);
  lv_obj_set_style_bg_opa(view.card, huang ? 192 : LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(view.card, huang ? 2 : 0, 0);
  lv_obj_set_style_border_color(view.card, lv_color_hex(theme.card_border), 0);
  lv_obj_set_style_border_opa(view.card, huang ? 220 : LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_color(view.time, lv_color_hex(theme.text), 0);
  lv_obj_set_style_text_color(view.date, lv_color_hex(theme.accent_soft), 0);
  lv_obj_set_style_text_color(view.percent, lv_color_hex(theme.accent_soft), 0);
  view.value = -2;
  refreshBattery();
}

bool createClockCard(lv_obj_t *page) {
  // 1. 主页三层信息
  const auto &theme = currentTheme();
  auto *card = view.card = shape(page, 384, 248, 36, theme.card);
  if (!card) return false;
  lv_obj_align(card, LV_ALIGN_CENTER, 0, 14);
  view.time = createLabel(card, "--:--", &clock_digits_76, theme.text);
  view.date = createLabel(card, "--月--日 · 周--", &ui_zh_20, theme.accent_soft);
  if (!view.time || !view.date || !createBattery(card)) return false;
  lv_obj_align(view.time, LV_ALIGN_CENTER, 0, -43);
  lv_obj_align(view.date, LV_ALIGN_CENTER, 0, 19);

  // 2. 红点与触摸区域分离，背景透明不遮挡饥荒壁纸，横向滑动交给 TileView
  auto *entry = lv_button_create(page);
  if (!entry) return false;
  styleSurface(entry, 0, 0);
  lv_obj_set_style_bg_opa(entry, LV_OPA_TRANSP, 0);
  lv_obj_set_size(entry, 64, 64);
  lv_obj_set_pos(entry, 378, 28);
  lv_obj_add_flag(entry, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  auto *dot = shape(entry, 44, 44, 22, 0xED3035);
  if (!dot || !bindButtonClick(entry, onShore)) return false;
  // 拖离、松手和 PRESS_LOST 清除父按钮状态时，圆点同步复原。
  lv_obj_add_flag(entry, LV_OBJ_FLAG_STATE_TRICKLE);
  lv_obj_set_style_bg_color(dot, lv_color_hex(0xC9232B), LV_STATE_PRESSED);
  lv_obj_center(dot);
  applyClockTheme();
  return true;
}

void refreshClock() {
  // 1. 只读系统时间，不在 UI 发起总线访问
  static constexpr const char *tWeekdays[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
  const auto now = TimeService::instance().now();
  char time[16] = "--:--";
  char date[48] = "--月--日 · 周--";
  if (now.valid) {
    std::snprintf(time, sizeof(time), "%02u:%02u", uint8_t(now.hour), uint8_t(now.minute));
    std::snprintf(date, sizeof(date), "%u月%u日 · %s", uint8_t(now.month), uint8_t(now.day),
                  tWeekdays[now.weekday]);
  }

  // 2. 有变化才重绘
  setLabelText(view.time, time);
  setLabelText(view.date, date);
  refreshBattery();
}
}
