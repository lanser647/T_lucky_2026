#include "ui/reminder_view.hpp"
#include "modules/power/power_manager.hpp"
#include "ui/system_controls.hpp"

#include <cstdio>

#include "apps/timer/timer_app.hpp"
#include "esp_timer.h"
#include "modules/alarm/alarm_service.hpp"
#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/time/time_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Reminder";
constexpr int64_t tRingUs = 90000000;
struct ReminderView {
  lv_display_t *display;
  lv_indev_t *touch;
  lv_timer_t *timer;
  lv_obj_t *layer;
  lv_obj_t *digits;
  int64_t stop_us;
  AlarmTone tone;
  bool countdown;
  bool announced;
  bool error;
};

ReminderView view{};

void removeLayer() {
  // 1. 中途覆盖或自动关闭，旧触摸目标必须先松手
  if (lv_indev_get_state(view.touch) == LV_INDEV_STATE_PRESSED) {
    lv_indev_wait_release(view.touch);
  }

  // 2. 只删除顶层子树，不切换或借用底层页面
  const bool was_visible = view.layer || view.error;
  if (view.layer) {
    lv_obj_delete(view.layer);
    view.layer = nullptr;
    view.digits = nullptr;
  }
  view.error = false;
  if (was_visible) resumePage();
}

void stopRing(bool automatic) {
  SoundService::instance().stopAlarm();
  view.stop_us = 0;
  removeLayer();
  TL_LOGI("Alarm stopped: %s", automatic ? "timeout" : "user");
}

void onDismiss(lv_event_t *) {
  if (view.stop_us) {
    stopRing(false);
  } else {
    SoundService::instance().stopCountdown();
    view.countdown = false;
    view.announced = false;
    removeLayer();
    TL_LOGI("Countdown dismissed");
  }
}

bool createLayer(bool alarm) {
  // 1. 在显示器顶层创建整屏触摸屏障
  auto *layer = lv_obj_create(lv_display_get_layer_top(view.display));
  if (!layer) {
    return false;
  }
  const auto &theme = currentTheme();
  styleSurface(layer, theme.bg, 0);
  lv_obj_set_size(layer, 480, 480);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_GESTURE_BUBBLE);

  // 2. 仅保留时间、提示和关闭操作
  const char *alarm_text = view.tone == AlarmTone::Gentle ? "到点儿了到点儿了！" : "起床啦静静静~";
  auto *digits = createLabel(layer, alarm ? "--:--" : "00:00:00", &clock_digits_76, theme.text);
  auto *message = createLabel(layer, alarm ? alarm_text : "时间到啦~", &ui_zh_20, theme.accent_soft);
  auto *close = createAction(layer, alarm ? "关闭闹钟" : "知道啦", 272, 68, onDismiss);
  if (!digits || !message || !close) {
    lv_obj_delete(layer);
    return false;
  }
  lv_obj_align(digits, LV_ALIGN_CENTER, 0, -74);
  lv_obj_align(message, LV_ALIGN_CENTER, 0, 4);
  lv_obj_align(close, LV_ALIGN_CENTER, 0, 115);
  lv_obj_set_style_radius(close, 34, 0);
  lv_obj_set_style_bg_color(close, lv_color_hex(theme.primary), 0);
  view.layer = layer;
  view.digits = digits;
  return true;
}

void onCheck(lv_timer_t *) {
  checkReminders();
}

}

bool hasReminder() { return view.stop_us || view.countdown; }

void dismissReminder() {
  if (hasReminder()) onDismiss(nullptr);
}

void checkReminders() {
  if (powerStage() != PowerStage::Idle) return;
  // 1. 先收取闹钟，保留尚未确认的倒计时，连续两次闹钟重新计算静音期限
  const auto now = esp_timer_get_time();
  AlarmTone tone = AlarmTone::Energetic;
  if (AlarmService::instance().takeRing(tone)) {
    removeLayer();
    view.tone = tone;
    view.stop_us = now + tRingUs;
    const bool audio = SoundService::instance().startAlarm(tone);
    TL_LOGI("Alarm started, tone=%u audio=%d", unsigned(tone), audio);
  } else if (view.stop_us && now >= view.stop_us) {
    stopRing(true);
  }
  if (TimerApp::takeCompletion()) {
    view.countdown = true;
  }
  const bool alarm = view.stop_us != 0;
  if (!alarm && !view.countdown) {
    return;
  }

  // 2. 每次提醒只建一层，闹钟结束后再显示倒计时
  if (!view.layer) {
    if (lv_indev_get_state(view.touch) == LV_INDEV_STATE_PRESSED) {
      lv_indev_wait_release(view.touch);
    }
    prepareReminder();
    if (!createLayer(alarm)) {
      if (!view.error) {
        TL_LOGE("Create reminder layer failed");
        view.error = true;
      }
      return;
    }
    if (!alarm && !view.announced) {
      view.announced = true;
      SoundService::instance().playCountdown();
      TL_LOGI("Countdown displayed");
    }
  }

  // 3. 响铃期间保持当前时分
  if (alarm) {
    const auto date = TimeService::instance().now();
    char text[16] = "--:--";
    if (date.valid) {
      std::snprintf(text, sizeof(text), "%02u:%02u", unsigned(date.hour), unsigned(date.minute));
    }
    setLabelText(view.digits, text);
  }
}

bool reminder_init(lv_display_t *display, lv_indev_t *touch) {
  if (view.timer) {
    return true;
  }
  view.display = display;
  view.touch = touch;
  view.timer = lv_timer_create(onCheck, 100, nullptr);
  if (!view.timer) {
    TL_LOGE("Cannot start reminder timer");
    return false;
  }
  TL_LOGI("Reminder timer ready");
  return true;
}

}
