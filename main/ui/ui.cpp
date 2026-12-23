#include "ui/ui.hpp"

#include <cstdio>
#include <cstring>

#include "apps/alarm/alarm_app.hpp"
#include "apps/game_2048/game_2048_app.hpp"
#include "apps/pomodoro/pomodoro_app.hpp"
#include "apps/settings/settings_app.hpp"
#include "apps/timer/timer_app.hpp"
#include "apps/wooden_fish/wooden_fish_app.hpp"
#include "esp_lv_adapter.h"
#include "modules/display/display.hpp"
#include "modules/log/log.hpp"
#include "modules/time/time_service.hpp"
#include "platform/display/display_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

constexpr uint8_t tStartupBrightnessPercent = 30;
constexpr int32_t tTapTolerancePx = 16;
constexpr const char *tTag = "TL:UI";

struct FeatureItem {
  const char *const label;
  void (*const open)();
};

// LVGL 的 user_data 借用表项地址，表和字符串都要在建页函数返回后继续有效。
FeatureItem features[] = {
  {"番茄钟", PomodoroApp::open},
  {"闹钟", AlarmApp::open},
  {"计时器", TimerApp::open},
  {"2048", Game2048App::open},
  {"木鱼", WoodenFishApp::open},
  {"设置", SettingsApp::open},
};

// 页 0 为时钟，页 1 为功能入口，切页时复用这两个页面。
lv_obj_t *pages[2]{};

struct ClockView {
  lv_obj_t *time;
  lv_obj_t *date;
  lv_timer_t *timer;
};

ClockView clock_view{};

void refreshClock() {
  // 1. 从同一份系统时间快照生成时分和日期
  static constexpr const char *tWeekdays[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
  const auto now = TimeService::instance().now();
  char time[16] = "--:--";
  char date[48] = "--月--日 · 周--";
  if (now.valid) {
    std::snprintf(time, sizeof(time), "%02u:%02u", uint8_t(now.hour), uint8_t(now.minute));
    std::snprintf(date, sizeof(date), "%u月%u日 · %s", uint8_t(now.month), uint8_t(now.day),
                  tWeekdays[now.weekday]);
  }

  // 2. 仅复制变化的文本，局部缓冲区不交给 LVGL 长期持有
  if (std::strcmp(lv_label_get_text(clock_view.time), time) != 0) {
    lv_label_set_text(clock_view.time, time);
  }
  if (std::strcmp(lv_label_get_text(clock_view.date), date) != 0) {
    lv_label_set_text(clock_view.date, date);
  }
}

void onClockTimer(lv_timer_t *) {
  refreshClock();
}

// LVGL 识别到页面手势时，在 LVGL 任务中调用。
void onPageGesture(lv_event_t *event) {
  // 1. 确认手势来自注册时绑定的触摸设备
  auto *touch = lv_event_get_indev(event);
  if (!touch || touch != lv_event_get_user_data(event)) {
    return;
  }

  // 2. 根据当前页和滑动方向选择目标页
  auto *current = lv_display_get_screen_active(lv_indev_get_display(touch));
  const auto direction = lv_indev_get_gesture_dir(touch);
  lv_obj_t *next = nullptr;
  if (current == pages[0] && direction == LV_DIR_LEFT) {
    next = pages[1];
  } else if (current == pages[1] && direction == LV_DIR_RIGHT) {
    next = pages[0];
  }

  // 3. 手势即使不切页也要取消点击，松手时由 LVGL 发送 PRESS_LOST
  lv_indev_wait_release(touch);
  if (next == pages[0]) {
    TL_LOGI("Switch page: Features -> Clock");
    showClockPage();
  } else if (next) {
    TL_LOGI("Switch page: Clock -> Features");
    lv_timer_pause(clock_view.timer);
    lv_screen_load(next);
  }
}

lv_obj_t *createPage(lv_indev_t *touch) {
  // 1. 创建独立页面
  auto *page = lv_obj_create(nullptr);
  if (!page) {
    return nullptr;
  }

  // 2. 设置背景并绑定手势回调，失败时删除页面
  styleSurface(page, tBackgroundColor, 0);
  // 从网格空隙起滑时锁定页面，跨过按钮也不重置手势轨迹。
  lv_obj_add_flag(page, LV_OBJ_FLAG_PRESS_LOCK);
  if (!lv_obj_add_event_cb(page, onPageGesture, LV_EVENT_GESTURE, touch)) {
    lv_obj_delete(page);
    return nullptr;
  }
  return page;
}

lv_obj_t *createClockPage(lv_indev_t *touch) {
  // 1. 创建时钟页
  auto *page = createPage(touch);
  if (!page) {
    return nullptr;
  }

  // 2. 创建圆角卡片并居中
  auto *card = lv_obj_create(page);
  if (!card) {
    lv_obj_delete(page);
    return nullptr;
  }

  styleSurface(card, tClockCardColor, 30);
  lv_obj_set_size(card, 336, 176);
  lv_obj_center(card);

  // 3. 创建时间、日期和电量占位文字
  auto *time = createLabel(card, "--:--", &clock_digits_48, tTextColor);
  auto *date = createLabel(card, "--月--日 · 周--", &ui_zh_20, tAccentColor);
  auto *battery = createLabel(page, "--%", &lv_font_montserrat_18, tAccentColor);
  if (!time || !date || !battery) {
    lv_obj_delete(page);
    return nullptr;
  }

  // 4. 将时间和日期放在卡片内，电量放在屏幕右上角
  lv_obj_align(time, LV_ALIGN_CENTER, 0, -16);
  lv_obj_align(date, LV_ALIGN_CENTER, 0, 25);
  lv_obj_align(battery, LV_ALIGN_TOP_RIGHT, -56, 32);

  // 5. 每次启动只注册一次时钟定时器
  auto *timer = lv_timer_create(onClockTimer, 1000, nullptr);
  if (!timer) {
    lv_obj_delete(page);
    return nullptr;
  }
  clock_view = {time, date, timer};
  return page;
}

void onFeatureEvent(lv_event_t *event) {
  // 1. 单触摸设备一次只有一个按压目标，每次按下重新记录起点
  static lv_point_t start{};
  static bool cancelled = false;
  auto *touch = lv_event_get_indev(event);
  if (!touch) {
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
  if (cancelled) {
    return;
  }
  auto *button = lv_event_get_current_target_obj(event);
  if (!lv_obj_hit_test(button, &point) || LV_ABS(point.x - start.x) > tTapTolerancePx ||
      LV_ABS(point.y - start.y) > tTapTolerancePx) {
    cancelled = true;
    lv_obj_remove_state(button, LV_STATE_PRESSED);
    return;
  }

  // 3. 只有正常松手产生的点击才调用入口
  if (code == LV_EVENT_CLICKED) {
    const auto *item = static_cast<const FeatureItem *>(lv_event_get_user_data(event));
    if (item && item->open) {
      item->open();
    }
  }
}

bool createFeatureButton(lv_obj_t *page, FeatureItem &item, int32_t index) {
  // 1. 清除默认样式后再叠加按压颜色，手势交给页面
  auto *button = lv_button_create(page);
  if (!button) {
    return false;
  }
  styleSurface(button, tButtonColor, 24);
  lv_obj_set_style_bg_color(button, lv_color_hex(tButtonPressedColor), LV_STATE_PRESSED);
  lv_obj_add_flag(button, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_set_grid_cell(button, LV_GRID_ALIGN_STRETCH, index % 2, 1,
                       LV_GRID_ALIGN_STRETCH, index / 2, 1);

  // 2. 标签默认不可点击，触摸文字时命中按钮
  auto *label = createLabel(button, item.label, &ui_zh_20, tTextColor);
  if (!label) {
    return false;
  }
  lv_obj_center(label);

  // 3. 共用一个回调，任一注册失败由调用方删除整页
  return lv_obj_add_event_cb(button, onFeatureEvent, LV_EVENT_PRESSED, &item) &&
         lv_obj_add_event_cb(button, onFeatureEvent, LV_EVENT_PRESSING, &item) &&
         lv_obj_add_event_cb(button, onFeatureEvent, LV_EVENT_CLICKED, &item);
}

lv_obj_t *createFeaturePage(lv_indev_t *touch) {
  // 1. 定义两列三行的网格尺寸
  constexpr static int32_t tColumns[] = {176, 176, LV_GRID_TEMPLATE_LAST};
  constexpr static int32_t tRows[] = {82, 82, 82, LV_GRID_TEMPLATE_LAST};
  constexpr int32_t tGap = 16;

  // 2. 创建功能页
  auto *page = createPage(touch);
  if (!page) {
    return nullptr;
  }

  // 3. 居中排列网格并设置行列间距
  lv_obj_set_grid_dsc_array(page, tColumns, tRows);
  lv_obj_set_grid_align(page, LV_GRID_ALIGN_CENTER, LV_GRID_ALIGN_CENTER);
  lv_obj_set_style_pad_column(page, tGap, 0);
  lv_obj_set_style_pad_row(page, tGap, 0);

  // 4. 按表中顺序创建按钮并绑定入口
  int32_t index = 0;
  for (auto &item : features) {
    if (!createFeatureButton(page, item, index)) {
      lv_obj_delete(page);
      return nullptr;
    }
    ++index;
  }
  return page;
}

void deletePages() {
  // 1. 释放定时器并清空借用的控件指针
  if (clock_view.timer) {
    lv_timer_delete(clock_view.timer);
    clock_view = {};
  }

  // 2. 释放已创建的屏幕
  for (auto *&page : pages) {
    if (page) {
      lv_obj_delete(page);
      page = nullptr;
    }
  }
}

esp_err_t startUiLocked(lv_display_t *display, lv_indev_t *touch) {
  // 1. 防止重复创建页面
  if (pages[0]) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 记录默认显示设备和原页面，临时切到目标显示设备
  auto *previous_default = lv_display_get_default();
  auto *previous_screen = lv_display_get_screen_active(display);
  lv_display_set_default(display);

  // 3. 创建两页并恢复默认显示设备，失败时清理页面
  pages[0] = createClockPage(touch);
  pages[1] = createFeaturePage(touch);
  lv_display_set_default(previous_default);
  if (!pages[0] || !pages[1]) {
    deletePages();
    return ESP_ERR_NO_MEM;
  }

  // 4. 加载时钟页并立即刷新首帧
  showClockPage();
  lv_refr_now(display);

  // 5. 设置亮度后开屏，开屏失败则恢复原页面并清理新页面
  setDisplayBrightness(tStartupBrightnessPercent);
  const auto result = setDisplayPower(true);
  if (result != ESP_OK) {
    lv_screen_load(previous_screen);
    deletePages();
  }
  return result;
}

}

void showClockPage() {
  // 1. 首帧和重新入场都立即核对时间
  refreshClock();

  // 2. 复用主页和定时器
  lv_screen_load(pages[0]);
  lv_timer_resume(clock_view.timer);
}

void showFeaturePage() {
  lv_screen_load(pages[1]);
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
  const auto result = startUiLocked(handles.display, handles.touch);
  esp_lv_adapter_unlock();
  return result;
}

}
