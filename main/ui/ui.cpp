#include "ui/ui.hpp"

#include <algorithm>

#include "apps/alarm/alarm_app.hpp"
#include "apps/game_2048/game_2048_app.hpp"
#include "apps/pomodoro/pomodoro_app.hpp"
#include "apps/settings/settings_app.hpp"
#include "apps/timer/timer_app.hpp"
#include "apps/wooden_fish/wooden_fish_app.hpp"
#include "esp_lv_adapter.h"
#include "modules/display/display.hpp"
#include "modules/display/screen_manager.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "platform/display/display_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/assets/images/app_icons.h"
#include "ui/assets/images/huang_wallpaper.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/alarm_edit_page.hpp"
#include "ui/pages/blessing_page.hpp"
#include "ui/pages/boot_page.hpp"
#include "ui/pages/clock_page.hpp"
#include "ui/pages/settings_page.hpp"
#include "ui/pages/shore_clock_page.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/reminder_view.hpp"
#include "ui/system_controls.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:UI";
constexpr uint32_t tNavShowMs = 120;
constexpr uint32_t tNavHoldMs = 700;
constexpr uint32_t tNavFadeMs = 250;

struct FeatureItem {
  const char *const label;
  void (*const open)();
  const lv_image_dsc_t *const icon;
};

// LVGL 的 user_data 借用表项地址，表和字符串都要在建页函数返回后继续有效。
FeatureItem features[] = {
  {"番茄钟", PomodoroApp::open, &icon_pomodoro},
  {"闹钟", AlarmApp::open, &icon_alarm},
  {"计时器", TimerApp::open, &icon_timer},
  {"2048", Game2048App::open, &icon_game_2048},
  {"木鱼", WoodenFishApp::open, &icon_wooden_fish},
  {"设置", SettingsApp::open, &icon_settings},
};

struct DesktopView {
  lv_obj_t *screen;
  lv_obj_t *wallpaper;
  lv_obj_t *tileview;
  lv_obj_t *tiles[2];
  lv_obj_t *nav_bar;
  lv_obj_t *nav_pills[2];
  lv_obj_t *icon_boxes[6];
  lv_obj_t *icon_labels[6];
};

DesktopView desktop{};
lv_timer_t *clock_timer = nullptr;
bool use_clock_for_reminders = false;

bool isDesktopActive() {
  return desktop.screen && lv_display_get_screen_active(getDisplayHandles().display) == desktop.screen;
}

bool isClockTileActive() {
  return desktop.tileview && lv_tileview_get_tile_active(desktop.tileview) == desktop.tiles[0];
}

void onClockTimer(lv_timer_t *) {
  // 1. 仅在独立检查创建失败时兼顾跨页提醒
  if (use_clock_for_reminders) {
    checkReminders();
  }

  // 2. 首页可见时更新时钟
  if (pageVisible()) refreshHome();
}

void updateNavIndicator() {
  if (!desktop.tileview || !desktop.nav_pills[0] || !desktop.nav_pills[1]) {
    return;
  }
  const int32_t sx = std::clamp<int32_t>(lv_obj_get_scroll_x(desktop.tileview), 0, 480);
  const int32_t left_w = 30 - (22 * sx) / 480;
  const int32_t right_w = 8 + (22 * sx) / 480;
  lv_obj_set_width(desktop.nav_pills[0], left_w);
  lv_obj_set_width(desktop.nav_pills[1], right_w);
}

void setNavAlpha(void *, int32_t value) {
  const auto opa = static_cast<lv_opa_t>(std::clamp<int32_t>(value, 0, 255));
  for (auto *pill : desktop.nav_pills) {
    if (pill) {
      lv_obj_set_style_bg_opa(pill, opa, 0);
    }
  }
}

void animateNav(int32_t target_opa, uint32_t duration_ms, uint32_t delay_ms) {
  if (!desktop.nav_pills[0]) return;
  const int32_t current = lv_obj_get_style_bg_opa(desktop.nav_pills[0], LV_PART_MAIN);
  lv_anim_delete(desktop.nav_bar, setNavAlpha);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, desktop.nav_bar);
  lv_anim_set_exec_cb(&anim, setNavAlpha);
  lv_anim_set_values(&anim, current, target_opa);
  lv_anim_set_duration(&anim, duration_ms);
  lv_anim_set_delay(&anim, delay_ms);
  lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
  lv_anim_start(&anim);
}

void onTileScroll(lv_event_t *event) {
  const auto code = lv_event_get_code(event);
  if (code == LV_EVENT_SCROLL_BEGIN) {
    updateNavIndicator();
    animateNav(220, tNavShowMs, 0);
  } else if (code == LV_EVENT_SCROLL) {
    updateNavIndicator();
  } else if (code == LV_EVENT_SCROLL_END) {
    updateNavIndicator();
    animateNav(0, tNavFadeMs, tNavHoldMs);
  } else if (code == LV_EVENT_VALUE_CHANGED) {
    const bool on_clock = isClockTileActive();
    TL_LOGI("Switch tile: %s", on_clock ? "Clock" : "Features");
    if (on_clock) {
      refreshClock();
      lv_timer_resume(clock_timer);
    } else if (!use_clock_for_reminders) {
      lv_timer_pause(clock_timer);
    }
    updateNavIndicator();
  }
}

void onFeatureEvent(lv_event_t *event) {
  const auto *item = static_cast<const FeatureItem *>(lv_event_get_user_data(event));
  if (item && item->open) {
    item->open();
  }
}

bool createFeatureTile(lv_obj_t *tile) {
  // 1. 定义 2 行 × 3 列图标网格，单元格 136 × 164，列间距 12，行间距 24
  constexpr static int32_t tColumns[] = {136, 136, 136, LV_GRID_TEMPLATE_LAST};
  constexpr static int32_t tRows[] = {164, 164, LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(tile, tColumns, tRows);
  lv_obj_set_grid_align(tile, LV_GRID_ALIGN_CENTER, LV_GRID_ALIGN_CENTER);
  lv_obj_set_style_pad_column(tile, 12, 0);
  lv_obj_set_style_pad_row(tile, 24, 0);

  // 2. 创建六个图标入口，横向拖动转交 TileView 不误触打开
  for (int32_t index = 0; index < 6; ++index) {
    auto &item = features[index];
    auto *cell = lv_button_create(tile);
    if (!cell) return false;
    styleSurface(cell, 0, 24);
    lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(cell, lv_color_hex(0x000000), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(cell, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_add_flag(cell, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    lv_obj_add_flag(cell, LV_OBJ_FLAG_STATE_TRICKLE);
    lv_obj_set_grid_cell(cell, LV_GRID_ALIGN_STRETCH, index % 3, 1,
                         LV_GRID_ALIGN_STRETCH, index / 3, 1);

    auto *icon_box = desktop.icon_boxes[index] = lv_obj_create(cell);
    if (!icon_box) return false;
    styleSurface(icon_box, 0, 28);
    lv_obj_set_size(icon_box, 100, 100);
    lv_obj_align(icon_box, LV_ALIGN_TOP_MID, 0, 10);
    lv_obj_set_style_clip_corner(icon_box, true, 0);
    lv_obj_remove_flag(icon_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_transform_pivot_x(icon_box, 50, 0);
    lv_obj_set_style_transform_pivot_y(icon_box, 50, 0);
    lv_obj_set_style_transform_scale(icon_box, 242, LV_STATE_PRESSED);

    auto *img = lv_image_create(icon_box);
    if (!img) return false;
    lv_image_set_src(img, item.icon);
    lv_obj_center(img);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);

    auto *label = desktop.icon_labels[index] = createLabel(cell, item.label, &ui_zh_20, currentTheme().text);
    if (!label) return false;
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 120);

    if (!bindButtonClick(cell, onFeatureEvent, &item)) {
      return false;
    }
  }
  return true;
}

bool createNavBar(lv_obj_t *screen) {
  // 1. 底部独立胶囊容器，不随 TileView 滚动且不拦截触摸
  auto *bar = desktop.nav_bar = lv_obj_create(screen);
  if (!bar) return false;
  styleSurface(bar, 0, 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
  lv_obj_set_size(bar, LV_SIZE_CONTENT, 12);
  lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -18);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(bar, 8, 0);

  // 2. 两条动态胶囊指示条，初始隐藏并在滑动时渐显
  for (int i = 0; i < 2; ++i) {
    auto *pill = desktop.nav_pills[i] = lv_obj_create(bar);
    if (!pill) return false;
    styleSurface(pill, currentTheme().nav_indicator, 3);
    lv_obj_set_size(pill, i == 0 ? 30 : 8, 6);
    lv_obj_set_style_bg_opa(pill, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  }
  return true;
}

bool createDesktop() {
  // 1. 创建常驻桌面屏并铺设饥荒壁纸（粉主题下隐藏）
  auto *screen = desktop.screen = lv_obj_create(nullptr);
  if (!screen) return false;
  styleSurface(screen, currentTheme().bg, 0);

  desktop.wallpaper = lv_image_create(screen);
  if (!desktop.wallpaper) return false;
  lv_image_set_src(desktop.wallpaper, &huang_wallpaper);
  lv_obj_set_pos(desktop.wallpaper, 0, 0);
  lv_obj_remove_flag(desktop.wallpaper, LV_OBJ_FLAG_CLICKABLE);

  // 2. 创建水平两页 TileView，保留构造时的吸附和 Tile 坐标样式，仅去掉背景边框与滚动条
  auto *tv = desktop.tileview = lv_tileview_create(screen);
  if (!tv) return false;
  lv_obj_set_pos(tv, 0, 0);
  lv_obj_set_size(tv, 480, 480);
  lv_obj_set_style_bg_opa(tv, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(tv, 0, 0);
  lv_obj_set_style_pad_all(tv, 0, 0);
  lv_obj_set_style_radius(tv, 0, 0);
  lv_obj_add_flag(tv, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);

  desktop.tiles[0] = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT);
  desktop.tiles[1] = lv_tileview_add_tile(tv, 1, 0, LV_DIR_LEFT);
  if (!desktop.tiles[0] || !desktop.tiles[1]) return false;
  for (auto *tile : desktop.tiles) {
    lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tile, 0, 0);
    lv_obj_set_style_pad_all(tile, 0, 0);
    lv_obj_set_style_radius(tile, 0, 0);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
  }

  // 3. 填充时钟页、图标六宫格与底部动态胶囊导航条
  if (!createClockCard(desktop.tiles[0]) || !createFeatureTile(desktop.tiles[1]) ||
      !createNavBar(screen)) {
    return false;
  }
  for (auto code : {LV_EVENT_SCROLL_BEGIN, LV_EVENT_SCROLL, LV_EVENT_SCROLL_END, LV_EVENT_VALUE_CHANGED}) {
    if (!lv_obj_add_event_cb(tv, onTileScroll, code, nullptr)) {
      return false;
    }
  }
  lv_obj_update_layout(tv);
  lv_tileview_set_tile(tv, desktop.tiles[0], LV_ANIM_OFF);
  clock_timer = lv_timer_create(onClockTimer, 1000, nullptr);
  if (!clock_timer) return false;
  refreshDesktopTheme();
  return true;
}

void deleteDesktop() {
  if (clock_timer) {
    lv_timer_delete(clock_timer);
    clock_timer = nullptr;
  }
  if (desktop.nav_bar) {
    lv_anim_delete(desktop.nav_bar, setNavAlpha);
  }
  if (desktop.screen) {
    lv_obj_delete(desktop.screen);
  }
  desktop = {};
}

void onBootFinished() {
  if (StorageNvs::instance().settings().boot_blessing && BlessingPage::open()) {
    return;
  }
  showClockPage();
}

esp_err_t startUiLocked(lv_display_t *display) {
  // 1. 防止重复创建桌面
  if (desktop.screen) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 应用持久化屏幕方向，再在目标显示设备上预创建桌面
  setDisplayRotation(StorageNvs::instance().settings().screen_rotation);
  auto *previous_default = lv_display_get_default();
  auto *previous_screen = lv_display_get_screen_active(display);
  lv_display_set_default(display);
  const bool ok = createDesktop();
  lv_display_set_default(previous_default);
  if (!ok) {
    deleteDesktop();
    return ESP_ERR_NO_MEM;
  }

  // 3. 优先加载开机动画页并刷新首帧，失败时退回普通时钟页
  lv_timer_pause(clock_timer);
  auto *boot = BootPage::create(onBootFinished);
  if (boot) {
    lv_screen_load(boot);
  } else {
    showClockPage();
  }
  lv_refr_now(display);

  // 4. 设置亮度后开屏，开屏失败则恢复原页面并清理资源
  applyBrightness(true);
  const auto result = setDisplayPower(true);
  if (result != ESP_OK) {
    lv_screen_load(previous_screen);
    if (boot) {
      lv_obj_delete(boot);
    }
    deleteDesktop();
  }
  return result;
}

}

void refreshDesktopTheme() {
  if (!desktop.screen) return;
  const auto &theme = currentTheme();
  const bool huang = isHuangTheme();
  lv_obj_set_style_bg_color(desktop.screen, lv_color_hex(theme.bg), 0);
  lv_obj_set_flag(desktop.wallpaper, LV_OBJ_FLAG_HIDDEN, !huang);
  // 荒主题下给六宫格加一层半透明暗色幕布，避免壁纸亮区影响图标名称可读性。
  lv_obj_set_style_bg_color(desktop.tiles[1], lv_color_hex(theme.bg), 0);
  lv_obj_set_style_bg_opa(desktop.tiles[1], huang ? 145 : LV_OPA_TRANSP, 0);
  for (int i = 0; i < 6; ++i) {
    lv_obj_set_style_text_color(desktop.icon_labels[i], lv_color_hex(theme.text), 0);
    lv_obj_set_style_border_width(desktop.icon_boxes[i], huang ? 2 : 0, 0);
    lv_obj_set_style_border_color(desktop.icon_boxes[i], lv_color_hex(theme.card_border), 0);
    lv_obj_set_style_border_opa(desktop.icon_boxes[i], huang ? 210 : LV_OPA_TRANSP, 0);
  }
  for (auto *pill : desktop.nav_pills) {
    lv_obj_set_style_bg_color(pill, lv_color_hex(theme.nav_indicator), 0);
  }
  applyClockTheme();
}

void navigateBack(bool home) {
  // 1. 开机期间或海岸过渡中屏蔽返回，祝福页按右键直接进时钟主页
  if (BootPage::isActive() || ShoreClockPage::isTransitioning()) return;
  if (BlessingPage::isActive()) return BlessingPage::close();

  // 2. 扫码必须等网络清理结束，海岸返回走淡入淡出过渡
  auto *current = lv_display_get_screen_active(getDisplayHandles().display);
  if (TimeSyncPage::leave(home)) return;
  if (ShoreClockPage::isActive()) return ShoreClockPage::close();
  if (!home && (AlarmEditPage::cancel() || SettingsPage::back())) return;

  // 3. 在桌面六宫格时滑回时钟页；子页按 home 进时钟页，否则回六宫格并销毁子页
  if (current == desktop.screen) {
    if (!isClockTileActive()) {
      lv_tileview_set_tile(desktop.tileview, desktop.tiles[0], LV_ANIM_ON);
    }
    return;
  }
  if (home) showClockPage();
  else showFeaturePage();
  lv_obj_delete(current);
}

void openShortcutApp() {
  // 1. 快捷入口离开海岸后仍按普通应用规则返回六宫格
  if (ShoreClockPage::isTransitioning()) return;
  if (ShoreClockPage::isActive()) showFeaturePage();

  // 2. 只从桌面主页或功能页打开番茄钟
  if (isDesktopActive()) PomodoroApp::open();
}

void refreshHome() {
  if (ShoreClockPage::isActive()) return ShoreClockPage::syncTime();
  if (isDesktopActive() && isClockTileActive()) refreshClock();
}

void showClockPage() {
  // 1. 首帧和重新入场都立即核对时间并切到时钟 Tile
  refreshClock();
  lv_tileview_set_tile(desktop.tileview, desktop.tiles[0], LV_ANIM_OFF);
  updateNavIndicator();

  // 2. 复用常驻桌面屏和时钟定时器
  lv_screen_load(desktop.screen);
  lv_timer_resume(clock_timer);
}

void showFeaturePage() {
  if (!use_clock_for_reminders) lv_timer_pause(clock_timer);
  lv_tileview_set_tile(desktop.tileview, desktop.tiles[1], LV_ANIM_OFF);
  updateNavIndicator();
  lv_screen_load(desktop.screen);
}

esp_err_t ui_init() {
  // 1. 检查显示和触摸句柄是否就绪
  const auto &handles = getDisplayHandles();
  if (!handles.display || !handles.touch) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 等待获取 LVGL 锁
  const auto lock_result = esp_lv_adapter_lock(-1);
  if (lock_result != ESP_OK) {
    return lock_result;
  }

  // 3. 持锁创建首屏，返回前统一解锁
  const auto result = startUiLocked(handles.display);
  if (result == ESP_OK) {
    // 内存不足时借用已有的 1 s 时钟检查，降级后离页也保持检查。
    use_clock_for_reminders = !reminder_init(handles.display, handles.touch);
    if (use_clock_for_reminders) {
      lv_timer_resume(clock_timer);
    }
    if (!controls_init()) TL_LOGE("System controls unavailable");
  }
  esp_lv_adapter_unlock();
  return result;
}

}
