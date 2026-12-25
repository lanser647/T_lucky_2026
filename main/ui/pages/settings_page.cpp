#include "ui/pages/settings_page.hpp"

#include <cstdio>

#include "apps/settings/settings_app.hpp"
#include "modules/audio/sound_service.hpp"
#include "modules/display/screen_manager.hpp"
#include "modules/log/log.hpp"
#include "platform/display/display_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/about_page.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/toast.hpp"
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
  {"扫码设置", "校时 · 学习项", LV_SYMBOL_WIFI, 0xDBE7EF, 0x57788D},
  {"按键说明", "实体按键", LV_SYMBOL_KEYBOARD, 0xEAE0F2, 0x836497},
  {"关于设备", "T_lucky", LV_SYMBOL_LIST, 0xDCEBE1, 0x527F70},
};

struct SettingsView {
  lv_obj_t *screen;
  lv_obj_t *detail;
  lv_obj_t *summary[2];
  lv_obj_t *value;
  lv_obj_t *warning;
  lv_obj_t *theme_btns[2];
  bool sound;
};
SettingsView view{};

void openDetail(unsigned i);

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

void onDeleted(lv_event_t *event) {
  StorageNvs::instance().save();
  if (lv_event_get_current_target_obj(event) == view.screen) {
    view = {};
  }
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

void onRotationLock(lv_event_t *event) {
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.rotation_locked = lv_obj_has_state(lv_event_get_current_target_obj(event), LV_STATE_CHECKED);
  if (settings.rotation_locked) {
    settings.screen_rotation = displayRotation();
  }
  storage.update(settings);
  storage.save();
  Toast::show(settings.rotation_locked ? "屏幕方向已锁定" : "自动旋转已开启");
  TL_LOGI("Rotation locked=%d dir=%u", settings.rotation_locked, unsigned(settings.screen_rotation));
}

void onThemeSelected(lv_event_t *event) {
  const uint8_t target = lv_event_get_current_target_obj(event) == view.theme_btns[1] ? 1 : 0;
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  if (settings.ui_theme == target) return;

  // 1. 立即保存主题并刷新常驻桌面，再原位重建设置页与屏幕管理子页
  settings.ui_theme = target;
  storage.update(settings);
  storage.save();
  refreshDesktopTheme();
  TL_LOGI("UI theme switched to %s", target ? "Huang" : "Pink");

  // 2. 创建失败保留原视图；成功后异步释放旧屏，避免在点击回调内同步销毁祖先屏
  const auto old_view = view;
  view = {};
  auto *fresh = SettingsPage::create();
  if (!fresh) {
    view = old_view;
    TL_LOGE("Recreate settings page after theme switch failed");
    return;
  }
  lv_screen_load(fresh);
  openDetail(0);
  if (old_view.screen) lv_obj_delete_async(old_view.screen);
  Toast::show(target ? "已切换至荒主题" : "已切换至粉主题");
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

bool createSliderCard(lv_obj_t *parent, int y, bool sound) {
  // 1. 数字与轨道共用一张卡片
  const auto &theme = currentTheme();
  const auto settings = StorageNvs::instance().settings();
  const unsigned value = sound ? settings.volume : settings.brightness;
  view.sound = sound;
  auto *card = createCard(parent, y, 132);
  if (!card) return false;
  auto *label = createLabel(card, sound ? "全局音量" : "屏幕亮度", &ui_zh_20, theme.text);
  view.value = createLabel(card, "", &lv_font_montserrat_28, theme.accent_soft);
  auto *slider = lv_slider_create(card);
  if (!label || !view.value || !slider) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, -29);
  lv_label_set_text_fmt(view.value, "%u%%", value);
  lv_obj_align(view.value, LV_ALIGN_RIGHT_MID, -24, -29);

  // 2. 增加轨道触摸高度，设置初值后再监听
  lv_obj_set_size(slider, 348, 14);
  lv_obj_align(slider, LV_ALIGN_CENTER, 0, 24);
  lv_obj_set_ext_click_area(slider, 18);
  lv_obj_set_style_bg_color(slider, lv_color_hex(theme.track), 0);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(slider, lv_color_hex(theme.progress), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider, lv_color_hex(theme.accent), LV_PART_KNOB);
  lv_obj_set_style_pad_all(slider, 9, LV_PART_KNOB);
  lv_slider_set_range(slider, sound ? 0 : 10, 100);
  lv_slider_set_value(slider, value, LV_ANIM_OFF);
  return lv_obj_add_event_cb(slider, onSlider, LV_EVENT_VALUE_CHANGED, nullptr) &&
         lv_obj_add_event_cb(slider, onSlider, LV_EVENT_RELEASED, nullptr);
}

bool createSound() {
  if (!createSliderCard(view.detail, 94, true)) return false;
  view.warning = createLabel(view.detail, "当前音量为零，闹钟将仅显示画面。", &ui_zh_20, currentTheme().accent_soft);
  if (!view.warning) return false;
  lv_obj_align(view.warning, LV_ALIGN_CENTER, 0, 28);
  lv_obj_set_flag(view.warning, LV_OBJ_FLAG_HIDDEN, StorageNvs::instance().settings().volume != 0);
  return true;
}

bool createSwitchCard(lv_obj_t *list, int y, const char *title, bool checked, lv_event_cb_t on_change) {
  const auto &theme = currentTheme();
  auto *card = createCard(list, y, 76);
  if (!card) return false;
  auto *label = createLabel(card, title, &ui_zh_20, theme.text);
  auto *toggle = lv_switch_create(card);
  if (!label || !toggle) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, 0);
  lv_obj_set_size(toggle, 68, 38);
  lv_obj_set_ext_click_area(toggle, 8);
  lv_obj_align(toggle, LV_ALIGN_RIGHT_MID, -22, 0);
  lv_obj_set_style_bg_color(toggle, lv_color_hex(theme.track), 0);
  lv_obj_set_style_bg_color(toggle, lv_color_hex(theme.switch_on), uint32_t(LV_PART_INDICATOR) | LV_STATE_CHECKED);
  lv_obj_set_state(toggle, LV_STATE_CHECKED, checked);
  return lv_obj_add_event_cb(toggle, on_change, LV_EVENT_VALUE_CHANGED, nullptr) != nullptr;
}

bool createScreenControls() {
  // 1. 屏幕管理使用纵向滚动列表容纳 5 项设置
  auto *list = createScrollList(view.detail);
  if (!list) return false;
  lv_obj_set_style_pad_bottom(list, 20, 0);
  const auto &theme = currentTheme();
  const auto settings = StorageNvs::instance().settings();
  if (!createSliderCard(list, 2, false)) return false;

  // 2. 自动熄屏时间滚轮
  auto *card = createCard(list, 146, 132);
  if (!card) return false;
  auto *label = createLabel(card, "自动熄屏", &ui_zh_20, theme.text);
  auto *roller = lv_roller_create(card);
  if (!label || !roller) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, 0);
  styleSurface(roller, theme.card, 18);
  lv_obj_set_style_text_font(roller, &ui_zh_20, 0);
  lv_obj_set_style_text_align(roller, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(roller, lv_color_hex(theme.roller_dim), 0);
  lv_obj_set_style_text_color(roller, lv_color_hex(theme.text), LV_PART_SELECTED);
  lv_obj_set_style_text_line_space(roller, 12, 0);
  lv_obj_set_style_bg_color(roller, lv_color_hex(theme.button), LV_PART_SELECTED);
  lv_obj_set_style_bg_opa(roller, LV_OPA_COVER, LV_PART_SELECTED);
  lv_obj_set_style_radius(roller, 14, LV_PART_SELECTED);
  lv_roller_set_options(roller, "15秒\n30秒\n1分钟\n3分钟\n5分钟\n10分钟\n永不", LV_ROLLER_MODE_NORMAL);
  lv_roller_set_visible_row_count(roller, 3);
  lv_obj_set_width(roller, 162);
  lv_obj_align(roller, LV_ALIGN_RIGHT_MID, -16, 0);
  lv_roller_set_selected(roller, timeoutIndex(settings.timeout_s), LV_ANIM_OFF);
  if (!lv_obj_add_event_cb(roller, onTimeout, LV_EVENT_VALUE_CHANGED, nullptr)) return false;

  // 3. USB 常亮开关
  if (!createSwitchCard(list, 290, "接入电源时保持亮屏", settings.keep_awake, onExternal)) {
    return false;
  }

  // 4. 主题风格：粉 / 荒
  card = createCard(list, 378, 76);
  if (!card) return false;
  label = createLabel(card, "主题风格", &ui_zh_20, theme.text);
  auto *seg = lv_obj_create(card);
  if (!label || !seg) return false;
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 24, 0);
  styleSurface(seg, theme.bg, 22);
  lv_obj_set_size(seg, 168, 44);
  lv_obj_align(seg, LV_ALIGN_RIGHT_MID, -18, 0);
  constexpr const char *tThemeNames[2] = {"粉", "荒"};
  for (int i = 0; i < 2; ++i) {
    auto *btn = view.theme_btns[i] = createAction(seg, tThemeNames[i], 78, 36, onThemeSelected);
    if (!btn) return false;
    lv_obj_set_pos(btn, 4 + i * 82, 4);
    lv_obj_set_style_radius(btn, 18, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(theme.bg), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(theme.accent), LV_STATE_CHECKED);
    auto *lbl = lv_obj_get_child(btn, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(theme.accent_soft), 0);
    lv_obj_set_style_text_color(lbl, lv_color_white(), LV_STATE_CHECKED);
    const bool selected = settings.ui_theme == i;
    lv_obj_set_state(btn, LV_STATE_CHECKED, selected);
    lv_obj_set_state(lbl, LV_STATE_CHECKED, selected);
  }

  // 5. 锁定屏幕方向开关
  return createSwitchCard(list, 466, "锁定屏幕方向", settings.rotation_locked, onRotationLock);
}

bool createGuide() {
  // 1. 按用户正视设备的顺序标出三键
  const auto &theme = currentTheme();
  const bool huang = isHuangTheme();
  constexpr uint32_t tPinkColors[] = {0xEAE0F2, 0xF5DDE3, 0xF9E5D1};
  constexpr uint32_t tHuangColors[] = {0x4A334F, 0x562A36, 0x54382B};
  const auto *colors = huang ? tHuangColors : tPinkColors;
  constexpr const char *tNames[] = {"左键", "中键", "右键"};
  constexpr const char *tShort[] = {"短按打开番茄钟", "短按熄屏或控制计时", "短按返回上一级"};
  constexpr const char *tLong[] = {"长按开启或关闭手电筒", "长按打开电源菜单", "长按返回时钟主页"};
  auto *device = createCard(view.detail, 104, 46);
  if (!device) return false;
  lv_obj_set_width(device, 316);
  lv_obj_set_style_border_width(device, 2, 0);
  lv_obj_set_style_border_color(device, lv_color_hex(theme.button_pressed), 0);

  // 2. 三张静态说明卡片使用相同的颜色顺序
  for (int i = 0; i < 3; ++i) {
    auto *key = lv_obj_create(view.detail);
    auto *card = createCard(view.detail, 162 + 88 * i, 80);
    if (!key || !card) return false;
    styleSurface(key, colors[i], 8);
    lv_obj_set_size(key, 56, 16);
    lv_obj_set_pos(key, 112 + 100 * i, 94);
    auto *name = createLabel(card, tNames[i], &ui_zh_20, theme.text);
    auto *first = createLabel(card, tShort[i], &ui_zh_20, theme.text);
    auto *second = createLabel(card, tLong[i], &ui_zh_20, theme.accent_soft);
    if (!name || !first || !second) return false;
    lv_obj_set_style_bg_color(name, lv_color_hex(colors[i]), 0);
    lv_obj_set_style_bg_opa(name, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(name, 14, 0);
    lv_obj_set_style_pad_all(name, 10, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_align(first, LV_ALIGN_LEFT_MID, 92, -15);
    lv_obj_align(second, LV_ALIGN_LEFT_MID, 92, 15);
  }
  auto *note = createLabel(view.detail, "闹钟响起时按任意键关闭响铃", &ui_zh_20, theme.accent_soft);
  if (!note) return false;
  lv_obj_align(note, LV_ALIGN_CENTER, 0, 205);
  return true;
}

void openDetail(unsigned i) {
  // 1. 扫码使用原来的异步退出路径
  if (i == 2) {
    if (!TimeSyncPage::open(view.screen)) TL_LOGE("Cannot create sync page");
    return;
  }

  // 2. 子页覆盖列表，退出保留滚动位置
  const auto &theme = currentTheme();
  view.detail = lv_obj_create(view.screen);
  if (!view.detail) return;
  styleSurface(view.detail, theme.bg, 0);
  lv_obj_set_size(view.detail, 480, 480);
  auto *back = createAction(view.detail, "返回", 90, 48, onBack);
  auto *title = createLabel(view.detail, tEntries[i].title, &ui_zh_20, theme.text);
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

void onOpen(lv_event_t *event) {
  openDetail(static_cast<unsigned>(uintptr_t(lv_event_get_user_data(event))));
}

bool createEntry(lv_obj_t *list, unsigned i) {
  const auto &theme = currentTheme();
  const bool huang = isHuangTheme();
  const auto &item = tEntries[i];
  auto *card = createCard(list, 2 + 78 * i, 68);
  if (!card) return false;
  lv_obj_set_style_bg_color(card, lv_color_hex(theme.button), LV_STATE_PRESSED);
  auto *badge = lv_obj_create(card);
  if (!badge) return false;
  styleSurface(badge, huang ? theme.button : item.tint, 15);
  lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(badge, 46, 46);
  lv_obj_align(badge, LV_ALIGN_LEFT_MID, 16, 0);
  auto *symbol = createLabel(badge, item.symbol, &lv_font_montserrat_18, huang ? theme.accent_soft : item.ink);
  auto *name = createLabel(card, item.title, &ui_zh_20, theme.text);
  auto *summary = createLabel(card, item.summary, &ui_zh_20, theme.accent_soft);
  auto *arrow = createLabel(card, LV_SYMBOL_RIGHT, &lv_font_montserrat_18, theme.text_muted);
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
  view.theme_btns[0] = view.theme_btns[1] = nullptr;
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
