#include "ui/pages/settings_page.hpp"

#include <cstdio>
#include "modules/audio/sound_service.hpp"
#include "modules/display/screen_manager.hpp"
#include "modules/log/log.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/about_page.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:Settings";
constexpr const char *tTimeoutLabels[] = {"15秒", "30秒", "1分钟", "3分钟", "5分钟", "10分钟", "永不"};
struct Entry {
  const char *title;
  const char *summary;
  const char *symbol;
  uint32_t tint;
  uint32_t ink;
};
constexpr Entry tEntries[] = {
  {"屏幕管理", "", LV_SYMBOL_IMAGE, 0xF9E5D1, 0xA86F41},
  {"声音管理", "", LV_SYMBOL_VOLUME_MAX, 0xF5DDE3, 0xA55C70},
  {"扫码校时", "北京时间", LV_SYMBOL_WIFI, 0xDBE7EF, 0x57788D},
  {"按键说明", "实体按键", LV_SYMBOL_KEYBOARD, 0xEAE0F2, 0x836497},
  {"关于设备", "T_lucky", LV_SYMBOL_LIST, 0xDCEBE1, 0x527F70},
};

struct SettingsView {
  lv_obj_t *screen;
  lv_obj_t *detail;
  lv_obj_t *summary[2];
  lv_obj_t *value;
  lv_obj_t *warning;
  bool sound;
};
SettingsView view{};

unsigned timeoutIndex(uint16_t seconds) {
  for (unsigned i = 0; i < 7; ++i) {
    if (tScreenTimeouts[i] == seconds) return i;
  }
  return 2;
}

void refreshSummary() {
  const auto settings = StorageNvs::instance().settings();
  lv_label_set_text_fmt(view.summary[0], "%u%% · %s", unsigned(settings.brightness),
                        tTimeoutLabels[timeoutIndex(settings.timeout_s)]);
  lv_label_set_text_fmt(view.summary[1], "%u%%", unsigned(settings.volume));
}

void onDeleted(lv_event_t *) {
  StorageNvs::instance().save();
  view = {};
}

void onBack(lv_event_t *) { navigateBack(); }

void onTimeout(lv_event_t *event) {
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.timeout_s = tScreenTimeouts[lv_roller_get_selected(lv_event_get_current_target_obj(event))];
  storage.update(settings);
  TL_LOGI("Screen timeout=%u s", unsigned(settings.timeout_s));
}

void onExternal(lv_event_t *event) {
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.keep_awake = lv_obj_has_state(lv_event_get_current_target_obj(event), LV_STATE_CHECKED);
  storage.update(settings);
  TL_LOGI("Keep awake on USB=%d", settings.keep_awake);
}

void onSlider(lv_event_t *event) {
  // 1. 拖动中只更新内存和预览，合并保存复用原定时器
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  const auto value = uint8_t(lv_slider_get_value(lv_event_get_current_target_obj(event)));
  if (lv_event_get_code(event) == LV_EVENT_VALUE_CHANGED) {
    lv_label_set_text_fmt(view.value, "%u%%", unsigned(value));
    if (view.sound) {
      settings.volume = value;
      SoundService::instance().setVolume(value);
      lv_obj_set_flag(view.warning, LV_OBJ_FLAG_HIDDEN, value != 0);
    } else {
      settings.brightness = value;
    }
    storage.update(settings);
    return;
  }

  // 2. 松手确认最终值，试听服从交互音偏好
  if (view.sound && value) SoundService::instance().play(SoundEffect::Click);
  if (!view.sound) applyBrightness(true);
  TL_LOGI("%s=%u%%", view.sound ? "Volume" : "Brightness", unsigned(value));
}

bool createSlider(bool sound) {
  // 1. 数字与轨道共用一张卡片
  const auto settings = StorageNvs::instance().settings();
  const unsigned value = sound ? settings.volume : settings.brightness;
  view.sound = sound;
  auto *card = createCard(view.detail, 94, 132);
  if (!card) return false;
  auto *label = createLabel(card, sound ? "全局音量" : "屏幕亮度", &ui_zh_20, tTextColor);
  view.value = createLabel(card, "", &lv_font_montserrat_28, tAccentColor);
  auto *slider = lv_slider_create(card);
  if (!label || !view.value || !slider) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, -29);
  lv_label_set_text_fmt(view.value, "%u%%", value);
  lv_obj_align(view.value, LV_ALIGN_RIGHT_MID, -24, -29);

  // 2. 增加轨道触摸高度，设置初值后再监听
  lv_obj_set_size(slider, 348, 14);
  lv_obj_align(slider, LV_ALIGN_CENTER, 0, 24);
  lv_obj_set_ext_click_area(slider, 18);
  lv_obj_set_style_bg_color(slider, lv_color_hex(tBackgroundColor), 0);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(slider, lv_color_hex(0xCF96A4), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider, lv_color_hex(tAccentColor), LV_PART_KNOB);
  lv_obj_set_style_pad_all(slider, 9, LV_PART_KNOB);
  lv_slider_set_range(slider, sound ? 0 : 10, 100);
  lv_slider_set_value(slider, value, LV_ANIM_OFF);
  return lv_obj_add_event_cb(slider, onSlider, LV_EVENT_VALUE_CHANGED, nullptr) &&
         lv_obj_add_event_cb(slider, onSlider, LV_EVENT_RELEASED, nullptr);
}

bool createSound() {
  if (!createSlider(true)) return false;
  view.warning = createLabel(view.detail, "当前音量为零，闹钟将仅显示画面。", &ui_zh_20, tAccentColor);
  if (!view.warning) return false;
  lv_obj_align(view.warning, LV_ALIGN_CENTER, 0, 28);
  lv_obj_set_flag(view.warning, LV_OBJ_FLAG_HIDDEN, StorageNvs::instance().settings().volume != 0);
  return true;
}

bool createScreenControls() {
  // 1. 时间选择器只滚动右侧三行
  if (!createSlider(false)) return false;
  const auto settings = StorageNvs::instance().settings();
  auto *card = createCard(view.detail, 238, 132);
  if (!card) return false;
  auto *label = createLabel(card, "自动熄屏", &ui_zh_20, tTextColor);
  auto *roller = lv_roller_create(card);
  if (!label || !roller) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, 0);
  styleSurface(roller, tClockCardColor, 18);
  lv_obj_set_style_text_font(roller, &ui_zh_20, 0);
  lv_obj_set_style_text_align(roller, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(roller, lv_color_hex(0xA8848D), 0);
  lv_obj_set_style_text_color(roller, lv_color_hex(tTextColor), LV_PART_SELECTED);
  lv_obj_set_style_text_line_space(roller, 12, 0);
  lv_obj_set_style_bg_color(roller, lv_color_hex(tButtonColor), LV_PART_SELECTED);
  lv_obj_set_style_bg_opa(roller, LV_OPA_COVER, LV_PART_SELECTED);
  lv_obj_set_style_radius(roller, 14, LV_PART_SELECTED);
  lv_roller_set_options(roller, "15秒\n30秒\n1分钟\n3分钟\n5分钟\n10分钟\n永不", LV_ROLLER_MODE_NORMAL);
  lv_roller_set_visible_row_count(roller, 3);
  lv_obj_set_width(roller, 162);
  lv_obj_align(roller, LV_ALIGN_RIGHT_MID, -16, 0);
  lv_roller_set_selected(roller, timeoutIndex(settings.timeout_s), LV_ANIM_OFF);
  if (!lv_obj_add_event_cb(roller, onTimeout, LV_EVENT_VALUE_CHANGED, nullptr)) return false;

  // 2. USB 常亮只影响普通空闲策略
  card = createCard(view.detail, 382, 76);
  if (!card) return false;
  label = createLabel(card, "接入电源时保持亮屏", &ui_zh_20, tTextColor);
  auto *toggle = lv_switch_create(card);
  if (!label || !toggle) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, 0);
  lv_obj_set_size(toggle, 68, 38);
  lv_obj_set_ext_click_area(toggle, 8);
  lv_obj_align(toggle, LV_ALIGN_RIGHT_MID, -22, 0);
  lv_obj_set_style_bg_color(toggle, lv_color_hex(tButtonColor), 0);
  lv_obj_set_style_bg_color(toggle, lv_color_hex(tAccentColor), uint32_t(LV_PART_INDICATOR) | LV_STATE_CHECKED);
  lv_obj_set_state(toggle, LV_STATE_CHECKED, settings.keep_awake);
  return lv_obj_add_event_cb(toggle, onExternal, LV_EVENT_VALUE_CHANGED, nullptr);
}

bool createGuide() {
  // 1. 按用户正视设备的顺序标出三键
  constexpr uint32_t tColors[] = {0xEAE0F2, 0xF5DDE3, 0xF9E5D1};
  constexpr const char *tNames[] = {"左键", "中键", "右键"};
  constexpr const char *tShort[] = {"主页或六宫格短按打开番茄钟", "短按亮屏、熄屏或控制当前计时", "短按返回上一级"};
  constexpr const char *tLong[] = {"长按开启或关闭手电筒", "长按打开电源菜单", "长按返回时钟主页"};
  auto *device = createCard(view.detail, 104, 46);
  if (!device) return false;
  lv_obj_set_width(device, 316);
  lv_obj_set_style_border_width(device, 2, 0);
  lv_obj_set_style_border_color(device, lv_color_hex(tButtonPressedColor), 0);

  // 2. 三张静态说明卡片使用相同的颜色顺序
  for (int i = 0; i < 3; ++i) {
    auto *key = lv_obj_create(view.detail);
    auto *card = createCard(view.detail, 162 + 88 * i, 80);
    if (!key || !card) return false;
    styleSurface(key, tColors[i], 8);
    lv_obj_set_size(key, 56, 16);
    lv_obj_set_pos(key, 112 + 100 * i, 94);
    auto *name = createLabel(card, tNames[i], &ui_zh_20, tTextColor);
    auto *first = createLabel(card, tShort[i], &ui_zh_20, tTextColor);
    auto *second = createLabel(card, tLong[i], &ui_zh_20, tAccentColor);
    if (!name || !first || !second) return false;
    lv_obj_set_style_bg_color(name, lv_color_hex(tColors[i]), 0);
    lv_obj_set_style_bg_opa(name, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(name, 14, 0);
    lv_obj_set_style_pad_all(name, 10, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_align(first, LV_ALIGN_LEFT_MID, 92, -15);
    lv_obj_align(second, LV_ALIGN_LEFT_MID, 92, 15);
  }
  auto *note = createLabel(view.detail, "响铃时，按任意键即可关闭提醒。", &ui_zh_20, tAccentColor);
  if (!note) return false;
  lv_obj_align(note, LV_ALIGN_CENTER, 0, 205);
  return true;
}

void onOpen(lv_event_t *event) {
  // 1. 扫码使用原来的异步退出路径
  const auto i = uintptr_t(lv_event_get_user_data(event));
  if (i == 2) {
    if (!TimeSyncPage::open(view.screen)) TL_LOGE("Cannot create sync page");
    return;
  }

  // 2. 子页覆盖列表，退出保留滚动位置
  view.detail = lv_obj_create(view.screen);
  if (!view.detail) return;
  styleSurface(view.detail, tBackgroundColor, 0);
  lv_obj_set_size(view.detail, 480, 480);
  auto *back = createAction(view.detail, "返回", 90, 48, onBack);
  auto *title = createLabel(view.detail, tEntries[i].title, &ui_zh_20, tTextColor);
  if (back && title) {
    lv_obj_set_pos(back, 24, 24);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -192);
    bool ok = false;
    switch (i) {
      case 0: ok = createScreenControls(); break;
      case 1: ok = createSound(); break;
      case 3: ok = createGuide(); break;
      case 4: ok = createAbout(view.detail); break;
    }
    if (ok) return;
  }
  TL_LOGE("Settings detail failed");
  SettingsPage::back();
}

bool createEntry(lv_obj_t *list, unsigned i) {
  const auto &item = tEntries[i];
  auto *card = createCard(list, 2 + 78 * i, 68);
  if (!card) return false;
  lv_obj_set_style_bg_color(card, lv_color_hex(tButtonColor), LV_STATE_PRESSED);
  auto *badge = lv_obj_create(card);
  if (!badge) return false;
  styleSurface(badge, item.tint, 15);
  lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(badge, 46, 46);
  lv_obj_align(badge, LV_ALIGN_LEFT_MID, 16, 0);
  auto *symbol = createLabel(badge, item.symbol, &lv_font_montserrat_18, item.ink);
  auto *name = createLabel(card, item.title, &ui_zh_20, tTextColor);
  auto *summary = createLabel(card, item.summary, &ui_zh_20, tAccentColor);
  auto *arrow = createLabel(card, LV_SYMBOL_RIGHT, &lv_font_montserrat_18, 0xB58B92);
  if (!symbol || !name || !summary || !arrow) return false;
  lv_obj_center(symbol);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, 80, 0);
  lv_obj_align(summary, LV_ALIGN_RIGHT_MID, -52, 0);
  lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, -20, 0);
  if (i < 2) view.summary[i] = summary;
  return bindButtonClick(card, onOpen, reinterpret_cast<void *>(uintptr_t(i)));
}
}

bool SettingsPage::back() {
  if (!view.detail) return false;
  lv_obj_delete(view.detail);
  view.detail = view.value = view.warning = nullptr;
  refreshSummary();
  StorageNvs::instance().save();
  return true;
}

lv_obj_t *SettingsPage::create() {
  // 1. 复用二级屏标题栏
  view.screen = createAppScreen("设置", onDeleted);
  if (!view.screen) return nullptr;

  // 2. 列表单独滚动，按键和触摸共用退出逻辑
  auto *list = createScrollList(view.screen);
  for (unsigned i = 0; i < 5; ++i) {
    if (!list || !createEntry(list, i)) {
      lv_obj_delete(view.screen);
      return nullptr;
    }
  }
  refreshSummary();
  return view.screen;
}
}
