#include "ui/pages/timer_page.hpp"

#include <cstdio>

#include "apps/timer/timer_app.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

struct TimerView {
  lv_obj_t *screen;
  lv_obj_t *highlight;
  lv_obj_t *tabs[2];
  lv_obj_t *watch;
  lv_obj_t *digits;
  lv_obj_t *fraction;
  lv_obj_t *picker;
  lv_obj_t *rollers[3];
  lv_obj_t *arc;
  lv_obj_t *remaining;
  lv_obj_t *reset;
  lv_obj_t *action;
  lv_timer_t *refresh;
  bool painted;
  bool displayed_down;
  TimerState displayed_state;
  bool zero;
  lv_point_t start;
  uint32_t original;
};

TimerView view{};
bool down = false;

void onDeleted(lv_event_t *) {
  if (view.refresh) {
    lv_timer_delete(view.refresh);
  }
  view = {};
  TimerApp::close();
}

void onRefresh(lv_timer_t *) {
  TimerApp::refresh();
}

void onSlide(void *object, int32_t x) {
  lv_obj_set_x(static_cast<lv_obj_t *>(object), x);
}

void selectMode(bool countdown) {
  // 1. 点击和滑动共用一个选中状态
  if (down == countdown) {
    return;
  }
  down = countdown;
  lv_obj_update_layout(view.screen);

  // 2. 快速反向切换时从当前位置接续动画
  lv_anim_delete(view.highlight, onSlide);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, view.highlight);
  lv_anim_set_exec_cb(&a, onSlide);
  lv_anim_set_values(&a, lv_obj_get_x(view.highlight), down ? 172 : 4);
  lv_anim_set_duration(&a, 200);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_start(&a);
  TimerApp::refresh();
}

void onTab(lv_event_t *event) {
  selectMode(lv_event_get_current_target_obj(event) == view.tabs[1]);
}

int horizontalTravel(lv_indev_t *touch) {
  lv_point_t end;
  lv_indev_get_point(touch, &end);
  const auto dx = end.x - view.start.x;
  return LV_ABS(dx) >= 48 && LV_ABS(dx) > LV_ABS(end.y - view.start.y) * 2 ? dx : 0;
}

void onSwipe(lv_event_t *event) {
  // 1. 按下记录起点，横滑滚轮时保留原选项
  auto *touch = lv_event_get_indev(event);
  if (!touch) {
    return;
  }
  if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
    lv_indev_get_point(touch, &view.start);
    auto *target = lv_event_get_current_target_obj(event);
    if (lv_obj_check_type(target, &lv_roller_class)) {
      view.original = lv_roller_get_selected(target);
    }
    return;
  }

  // 2. 仅在松手时取净位移，慢滑也能切换，PRESS_LOST 不切换
  const int dx = horizontalTravel(touch);
  if (dx) {
    selectMode(dx < 0);
  }
}

bool bindSwipe(lv_obj_t *object) {
  lv_obj_add_flag(object, LV_OBJ_FLAG_PRESS_LOCK);
  return lv_obj_add_event_cb(object, onSwipe, LV_EVENT_PRESSED, nullptr) &&
         lv_obj_add_event_cb(object, onSwipe, LV_EVENT_RELEASED, nullptr);
}

void onChanged(lv_event_t *event) {
  // 滚轮类在 RELEASED 回调之前先发送 VALUE_CHANGED。
  auto *touch = lv_indev_active();
  if (touch && horizontalTravel(touch)) {
    lv_roller_set_selected(lv_event_get_current_target_obj(event), view.original, LV_ANIM_OFF);
    return;
  }
  TimerApp::setDuration(lv_roller_get_selected(view.rollers[0]) * 3600 +
                        lv_roller_get_selected(view.rollers[1]) * 60 +
                        lv_roller_get_selected(view.rollers[2]));
}

void onToggle(lv_event_t *) {
  TimerApp::toggle(down);
}

void onReset(lv_event_t *) {
  TimerApp::reset(down);
}

bool createTabs() {
  // 1. 连续底色和独立滑块
  const auto &theme = currentTheme();
  auto *bar = lv_obj_create(view.screen);
  if (!bar) {
    return false;
  }
  styleSurface(bar, theme.button, 26);
  lv_obj_set_size(bar, 344, 52);
  lv_obj_set_pos(bar, 68, 88);

  view.highlight = lv_obj_create(bar);
  if (!view.highlight) {
    return false;
  }
  styleSurface(view.highlight, theme.card, 22);
  lv_obj_set_size(view.highlight, 168, 44);
  lv_obj_set_pos(view.highlight, down ? 172 : 4, 4);

  // 2. 两个固定触摸区域始终在滑块上方
  for (int i = 0; i < 2; ++i) {
    auto *tab = view.tabs[i] = createAction(bar, i ? "倒计时" : "正计时", 172, 52, onTab);
    if (!tab || !bindSwipe(tab)) {
      return false;
    }
    lv_obj_set_x(tab, 172 * i);
    lv_obj_set_style_bg_opa(tab, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(tab, LV_OPA_40, LV_STATE_PRESSED);
  }
  return bindSwipe(view.screen);
}

bool createDisplays(uint32_t seconds) {
  // 1. 正计时采用两段数字，百分秒对齐主数字底部
  const auto &theme = currentTheme();
  view.watch = lv_obj_create(view.screen);
  view.picker = lv_obj_create(view.screen);
  view.arc = lv_arc_create(view.screen);
  if (!view.watch || !view.picker || !view.arc) {
    return false;
  }
  styleSurface(view.watch, theme.card, 32);
  lv_obj_set_size(view.watch, 416, 158);
  lv_obj_set_pos(view.watch, 32, 184);
  lv_obj_remove_flag(view.watch, LV_OBJ_FLAG_CLICKABLE);
  view.digits = createLabel(view.watch, "", &clock_digits_48, theme.text);
  view.fraction = createLabel(view.watch, "", &lv_font_montserrat_28, theme.accent_soft);
  if (!view.digits || !view.fraction) {
    return false;
  }
  lv_obj_align(view.digits, LV_ALIGN_RIGHT_MID, -133, 0);
  lv_obj_align(view.fraction, LV_ALIGN_LEFT_MID, 290, 6);

  // 2. 纵滑滚轮调时，横滑在 onChanged 中保留原选项
  styleSurface(view.picker, theme.bg, 0);
  lv_obj_set_size(view.picker, 400, 208);
  lv_obj_set_pos(view.picker, 40, 158);
  lv_obj_remove_flag(view.picker, LV_OBJ_FLAG_CLICKABLE);
  constexpr const char *tUnits[] = {"小时", "分钟", "秒钟"};
  const unsigned values[] = {seconds / 3600, seconds / 60 % 60, seconds % 60};
  for (int i = 0; i < 3; ++i) {
    auto *unit = createLabel(view.picker, tUnits[i], &ui_zh_20, theme.accent_soft);
    auto *roller = view.rollers[i] = createTimeRoller(view.picker, !i, values[i], onChanged);
    if (!unit || !roller || !bindSwipe(roller)) {
      return false;
    }
    lv_obj_align(unit, LV_ALIGN_TOP_MID, (i - 1) * 136, 8);
    lv_obj_align(roller, LV_ALIGN_TOP_MID, (i - 1) * 136, 44);
  }

  // 3. 倒计时圆环只作显示
  auto *arc = view.arc;
  lv_obj_remove_style_all(arc);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(arc, 228, 228);
  lv_obj_set_pos(arc, 126, 151);
  lv_arc_set_rotation(arc, 270);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 1000);
  lv_obj_set_style_arc_width(arc, 12, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, 12, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, lv_color_hex(theme.track), LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, lv_color_hex(theme.progress), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
  view.remaining = createLabel(arc, "", &clock_digits_36, theme.text);
  if (!view.remaining) {
    return false;
  }
  lv_obj_center(view.remaining);
  return true;
}

void updateDigits(lv_obj_t *label, unsigned seconds) {
  char text[20];
  std::snprintf(text, sizeof(text), "%02u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
  setLabelText(label, text);
}

}

void TimerPage::setVisible(bool visible) {
  if (!view.refresh) return;
  if (!visible) {
    lv_timer_pause(view.refresh);
  } else {
    view.painted = false;
    TimerApp::refresh();
  }
}

bool TimerPage::toggleIfOpen() {
  if (!view.screen) return false;
  onToggle(nullptr);
  return true;
}

lv_obj_t *TimerPage::create(uint32_t seconds) {
  // 1. 页面独占显示定时器
  if (view.screen) {
    return nullptr;
  }
  view.screen = createAppScreen("计时器", onDeleted);
  if (!view.screen) {
    return nullptr;
  }
  view.refresh = lv_timer_create(onRefresh, 40, nullptr);
  view.reset = createAction(view.screen, "复位", 148, 66, onReset);
  view.action = createAction(view.screen, "", 268, 66, onToggle);
  if (!view.refresh || !view.reset || !view.action || !createTabs() || !createDisplays(seconds)) {
    lv_obj_delete(view.screen);
    return nullptr;
  }

  // 2. 底部操作与番茄钟对齐
  lv_obj_set_pos(view.reset, 24, 390);
  lv_obj_set_pos(view.action, 188, 390);
  lv_obj_set_style_bg_color(view.action, lv_color_hex(currentTheme().primary), 0);
  lv_obj_set_style_opa(view.reset, LV_OPA_40, LV_STATE_DISABLED);
  lv_obj_set_style_opa(view.action, LV_OPA_40, LV_STATE_DISABLED);
  return view.screen;
}

void TimerPage::refresh(const Stopwatch &watch, const CountdownTimer &timer, uint64_t now_ms) {
  if (!view.screen) {
    return;
  }

  // 1. 只刷新当前可见的数字
  const auto state = down ? timer.state() : watch.state();
  const bool running = state == TimerState::Running;
  const bool idle = state == TimerState::Idle;
  if (!down) {
    const auto ms = watch.elapsedMs(now_ms);
    // 超长运行时改用较小字号，时分秒右边缘始终与百分秒分开。
    const auto *font = ms >= 3600000000ULL ? &lv_font_montserrat_28 : &clock_digits_48;
    if (lv_obj_get_style_text_font(view.digits, LV_PART_MAIN) != font) {
      lv_obj_set_style_text_font(view.digits, font, 0);
    }
    updateDigits(view.digits, ms / 1000);
    char fraction[5];
    std::snprintf(fraction, sizeof(fraction), ".%02u", unsigned(ms / 10 % 100));
    setLabelText(view.fraction, fraction);
  } else if (!idle) {
    const auto left = timer.remainingMs(now_ms);
    updateDigits(view.remaining, (left + 999) / 1000);
    lv_arc_set_value(view.arc, left / timer.durationSeconds());
  }

  // 2. 控件状态仅在切换模式或计时状态变化时刷新
  const bool zero = !timer.durationSeconds();
  if (view.painted && view.displayed_down == down && view.displayed_state == state && view.zero == zero) {
    return;
  }
  view.painted = true;
  view.displayed_down = down;
  view.displayed_state = state;
  view.zero = zero;
  lv_obj_set_flag(view.watch, LV_OBJ_FLAG_HIDDEN, down);
  lv_obj_set_flag(view.picker, LV_OBJ_FLAG_HIDDEN, !down || !idle);
  lv_obj_set_flag(view.arc, LV_OBJ_FLAG_HIDDEN, !down || idle);
  lv_obj_set_state(view.reset, LV_STATE_DISABLED, idle || (!down && running));
  lv_obj_set_state(view.action, LV_STATE_DISABLED, down && !timer.durationSeconds());
  setLabelText(lv_obj_get_child(view.action, 0), running ? "暂停" : idle ? "开始" : "继续");
  const auto &theme = currentTheme();
  for (int i = 0; i < 2; ++i) {
    lv_obj_set_style_text_color(lv_obj_get_child(view.tabs[i], 0),
                                lv_color_hex(i == down ? theme.text : theme.accent_soft), 0);
  }
  if (running) {
    lv_timer_resume(view.refresh);
  } else {
    lv_timer_pause(view.refresh);
  }
}

}
