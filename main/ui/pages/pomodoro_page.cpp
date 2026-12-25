// Layout adapted from Desk Buddy TimeToolsApp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, standalone 480 × 480 page.
#include "ui/pages/pomodoro_page.hpp"

#include <cstdio>
#include <cstring>

#include "apps/pomodoro/pomodoro_app.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

struct FocusView {
  lv_obj_t *screen;
  lv_obj_t *arc;
  lv_obj_t *time;
  lv_obj_t *status;
  lv_obj_t *count;
  lv_obj_t *less;
  lv_obj_t *more;
  lv_obj_t *action;
  lv_obj_t *confirm;
  PomodoroState state;
};

FocusView view{};

void onDeleted(lv_event_t *) {
  view = {};
  PomodoroApp::close();
}

void onToggleClicked(lv_event_t *) {
  PomodoroApp::toggle();
}

void onResetClicked(lv_event_t *) {
  if (view.state == PomodoroState::Running || view.state == PomodoroState::Paused) {
    lv_obj_remove_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  PomodoroApp::reset();
}

void onResetCancel(lv_event_t *) {
  lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
}

void onResetConfirm(lv_event_t *) {
  onResetCancel(nullptr);
  PomodoroApp::reset();
}

void onStepClicked(lv_event_t *event) {
  PomodoroApp::adjust(lv_event_get_current_target_obj(event) == view.more);
}

bool createDial() {
  // 1. 圆盘只作显示，时间与状态共用圆心定位
  const auto &theme = currentTheme();
  auto *dial = lv_obj_create(view.screen);
  if (!dial) {
    return false;
  }
  styleSurface(dial, theme.card, LV_RADIUS_CIRCLE);
  lv_obj_set_size(dial, 240, 240);
  lv_obj_set_pos(dial, 120, 88);
  lv_obj_remove_flag(dial, LV_OBJ_FLAG_CLICKABLE);

  // 2. 从十二点方向显示剩余比例，去掉旋钮和拖动
  auto *arc = lv_arc_create(dial);
  if (!arc) {
    return false;
  }
  view.arc = arc;
  lv_obj_remove_style_all(arc);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(arc, 240, 240);
  lv_obj_center(arc);
  lv_arc_set_rotation(arc, 270);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 100);
  lv_obj_set_style_arc_width(arc, 14, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, 14, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, lv_color_hex(theme.track), LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, lv_color_hex(theme.progress), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);

  // 3. 给 48 px 数字和状态行分别留出空间
  view.time = createLabel(dial, "", &clock_digits_48, theme.text);
  view.status = createLabel(dial, "", &ui_zh_20, theme.accent_soft);
  if (!view.time || !view.status) {
    return false;
  }
  lv_obj_align(view.time, LV_ALIGN_CENTER, 0, -16);
  lv_obj_align(view.status, LV_ALIGN_CENTER, 0, 29);
  return true;
}

lv_obj_t *createStep(const char *text, int32_t x) {
  // 1. 上下限及不可调整状态共用禁用样式
  auto *step = createAction(view.screen, text, 80, 80, onStepClicked);
  if (!step) {
    return nullptr;
  }
  lv_obj_set_pos(step, x, 168);
  lv_obj_set_style_opa(step, LV_OPA_40, LV_STATE_DISABLED);

  // 2. 数字和单位分两行居中
  auto *unit = createLabel(step, "分钟", &ui_zh_20, currentTheme().accent_soft);
  if (!unit) {
    return nullptr;
  }
  lv_obj_align(lv_obj_get_child(step, 0), LV_ALIGN_CENTER, 0, -13);
  lv_obj_align(unit, LV_ALIGN_CENTER, 0, 13);
  return step;
}

bool createControls() {
  // 1. 圆环两侧调时，下方显示本次开机完成次数
  const auto &theme = currentTheme();
  view.less = createStep("-5", 24);
  view.more = createStep("+5", 376);
  view.count = createLabel(view.screen, "", &ui_zh_20, theme.accent_soft);
  if (!view.less || !view.more || !view.count) {
    return false;
  }
  lv_obj_align(view.count, LV_ALIGN_CENTER, 0, 117);

  // 2. 底部主按钮随状态改变文案
  auto *reset = createAction(view.screen, "复位", 148, 66, onResetClicked);
  auto *primary = createAction(view.screen, "", 268, 66, onToggleClicked);
  if (!reset || !primary) {
    return false;
  }
  lv_obj_set_pos(reset, 24, 390);
  lv_obj_set_pos(primary, 188, 390);
  lv_obj_set_style_bg_color(primary, lv_color_hex(theme.primary), 0);
  view.action = lv_obj_get_child(primary, 0);

  // 3. 专注运行或暂停时复位需二次确认
  view.confirm = lv_obj_create(view.screen);
  if (!view.confirm) {
    return false;
  }
  styleSurface(view.confirm, theme.bg, 0);
  lv_obj_set_style_bg_opa(view.confirm, LV_OPA_90, 0);
  lv_obj_set_size(view.confirm, 480, 480);
  lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
  auto *title = createLabel(view.confirm, "确定结束当前专注？", &ui_zh_20, theme.text);
  auto *cancel = createAction(view.confirm, "取消", 144, 60, onResetCancel);
  auto *yes = createAction(view.confirm, "结束", 144, 60, onResetConfirm);
  if (!title || !cancel || !yes) {
    return false;
  }
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -46);
  lv_obj_set_pos(cancel, 88, 250);
  lv_obj_set_pos(yes, 248, 250);
  lv_obj_set_style_bg_color(yes, lv_color_hex(theme.primary), 0);
  return true;
}

void updateText(lv_obj_t *label, const char *text) {
  if (std::strcmp(lv_label_get_text(label), text) != 0) {
    lv_label_set_text(label, text);
  }
}

}

bool PomodoroPage::toggleIfOpen() {
  if (!view.screen) return false;
  if (view.confirm && !lv_obj_has_flag(view.confirm, LV_OBJ_FLAG_HIDDEN)) return true;
  onToggleClicked(nullptr);
  return true;
}

lv_obj_t *PomodoroPage::create() {
  // 1. 防止重复打开时覆盖仍在使用的控件
  if (view.screen) {
    return nullptr;
  }
  view.screen = createAppScreen("番茄钟", onDeleted);
  if (!view.screen) {
    return nullptr;
  }

  // 2. 未建完也走同一个删除回调，保留常驻计时核心
  if (!createDial() || !createControls()) {
    lv_obj_delete(view.screen);
    return nullptr;
  }
  return view.screen;
}

void PomodoroPage::refresh(const PomodoroTimer &timer) {
  // 1. 页面关闭后只保留业务检查，不访问旧控件
  if (!view.screen) {
    return;
  }
  static constexpr struct {
    const char *status;
    const char *action;
  } tLabels[] = {
    {"准备专注", "开始专注"}, {"专注中", "暂停"}, {"已暂停", "继续"}, {"本轮完成", "再来一轮"},
  };
  const auto &labels = tLabels[static_cast<unsigned>(timer.state())];

  // 2. 只更新发生变化的文字和剩余比例
  const auto seconds = timer.remainingSeconds();
  char text[64];
  std::snprintf(text, sizeof(text), "%02u:%02u", unsigned(seconds / 60), unsigned(seconds % 60));
  updateText(view.time, text);
  updateText(view.status, labels.status);
  updateText(view.action, labels.action);
  std::snprintf(text, sizeof(text), "本次开机已完成 %lu 轮", static_cast<unsigned long>(timer.completedCount()));
  updateText(view.count, text);
  lv_arc_set_value(view.arc, 100 - timer.progressPercent());

  // 3. 运行、暂停或到达对应限值时禁用调节，自然结束时自动收起复位确认
  view.state = timer.state();
  const bool locked = view.state == PomodoroState::Running || view.state == PomodoroState::Paused;
  if (!locked && view.confirm) {
    lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_set_state(view.less, LV_STATE_DISABLED, locked || timer.durationMinutes() <= PomodoroTimer::tMinMinutes);
  lv_obj_set_state(view.more, LV_STATE_DISABLED, locked || timer.durationMinutes() >= PomodoroTimer::tMaxMinutes);
}

}
