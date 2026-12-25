#include "ui/pages/pomodoro_page.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "apps/pomodoro/pomodoro_app.hpp"
#include "apps/pomodoro/study_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/toast.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {

constexpr uint32_t tNavShowMs = 120;
constexpr uint32_t tNavHoldMs = 700;
constexpr uint32_t tNavFadeMs = 250;
constexpr int32_t tDonutCenterX = 240;
constexpr int32_t tDonutCenterY = 148;
constexpr int32_t tDonutRadius = 86;
constexpr int32_t tDonutWidth = 30;
constexpr float tPi = 3.14159265f;

struct StatSlice {
  uint8_t item_id;
  uint32_t duration_s;
  int32_t start_deg; // 相对 12 点顺时针角度 [0, 360]
  int32_t end_deg;
  int32_t percent;
};

struct FocusView {
  lv_obj_t *screen;
  lv_obj_t *tileview;
  lv_obj_t *tiles[4]; // 0=统计(Page2), 1=计时(Page0), 2=学习项1-8(Page1), 3=学习项9-16(Page3)
  lv_obj_t *nav_bar;
  lv_obj_t *nav_dots[4];

  // Page0 计时控件
  lv_obj_t *item_dot;
  lv_obj_t *item_label;
  lv_obj_t *mode_btns[2];
  lv_obj_t *arc;
  lv_obj_t *time;
  lv_obj_t *status;
  lv_obj_t *count;
  lv_obj_t *less;
  lv_obj_t *more;
  lv_obj_t *secondary;
  lv_obj_t *secondary_label;
  lv_obj_t *primary;
  lv_obj_t *primary_label;
  lv_obj_t *confirm;

  // Page1 学习项目控件
  lv_obj_t *item_cards[tStudyItemCount];
  lv_obj_t *item_card_labels[tStudyItemCount];

  // Page2 学习统计控件
  lv_obj_t *stats_scroll;
  lv_obj_t *chart;
  lv_obj_t *chart_top;
  lv_obj_t *chart_total;
  lv_obj_t *slice_labels[tStudyItemCount];
  lv_obj_t *detail_pill;
  lv_obj_t *detail_dot;
  lv_obj_t *detail_text;
  lv_obj_t *detail_list;

  StatSlice slices[tStudyItemCount];
  size_t slice_count;
  uint32_t total_s;
  int8_t selected_slice;
  PomodoroState state;
  bool time_small_font;
};

FocusView view{};

void updateText(lv_obj_t *label, const char *text) {
  if (label && std::strcmp(lv_label_get_text(label), text) != 0) {
    lv_label_set_text(label, text);
  }
}

void formatShortDuration(uint32_t seconds, char *out, size_t cap) {
  if (seconds == 0) {
    std::snprintf(out, cap, "0m");
  } else if (seconds < 60) {
    std::snprintf(out, cap, "<1m");
  } else if (seconds < 3600) {
    std::snprintf(out, cap, "%um", unsigned(seconds / 60));
  } else {
    const unsigned h = unsigned(seconds / 3600);
    const unsigned m = unsigned((seconds % 3600) / 60);
    if (m == 0) std::snprintf(out, cap, "%uh", h);
    else std::snprintf(out, cap, "%uh %um", h, m);
  }
}

void formatExactDuration(uint32_t seconds, char *out, size_t cap) {
  const unsigned h = unsigned(seconds / 3600);
  const unsigned m = unsigned((seconds % 3600) / 60);
  const unsigned s = unsigned(seconds % 60);
  if (h > 0) {
    std::snprintf(out, cap, "%uh %um %us", h, m, s);
  } else if (m > 0) {
    if (s == 0) std::snprintf(out, cap, "%um", m);
    else std::snprintf(out, cap, "%um %us", m, s);
  } else {
    std::snprintf(out, cap, "%us", s);
  }
}

void updateNavIndicator() {
  if (!view.tileview || !view.nav_dots[0]) return;
  const int32_t sx = std::clamp<int32_t>(lv_obj_get_scroll_x(view.tileview), 0, 1440);
  for (int i = 0; i < 4; ++i) {
    const int32_t dist = std::abs(sx - i * 480);
    const int32_t w = dist >= 480 ? 8 : 24 - (16 * dist) / 480;
    lv_obj_set_width(view.nav_dots[i], w);
  }
}

void setNavAlpha(void *, int32_t value) {
  const auto opa = static_cast<lv_opa_t>(std::clamp<int32_t>(value, 0, 255));
  for (auto *dot : view.nav_dots) {
    if (dot) lv_obj_set_style_bg_opa(dot, opa, 0);
  }
}

void animateNav(int32_t target_opa, uint32_t duration_ms, uint32_t delay_ms) {
  if (!view.nav_bar || !view.nav_dots[0]) return;
  const int32_t current = lv_obj_get_style_bg_opa(view.nav_dots[0], LV_PART_MAIN);
  lv_anim_delete(view.nav_bar, setNavAlpha);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, view.nav_bar);
  lv_anim_set_exec_cb(&anim, setNavAlpha);
  lv_anim_set_values(&anim, current, target_opa);
  lv_anim_set_duration(&anim, duration_ms);
  lv_anim_set_delay(&anim, delay_ms);
  lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
  lv_anim_start(&anim);
}

void onTileEvent(lv_event_t *event) {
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
    updateNavIndicator();
    if (lv_tileview_get_tile_active(view.tileview) == view.tiles[0]) {
      PomodoroPage::refreshStats();
    }
  }
}

void onDeleted(lv_event_t *) {
  if (view.nav_bar) {
    lv_anim_delete(view.nav_bar, setNavAlpha);
  }
  view = {};
  PomodoroApp::close();
}

void onBackClicked(lv_event_t *) { navigateBack(false); }
void onToggleClicked(lv_event_t *) { PomodoroApp::toggle(); }

void onSecondaryClicked(lv_event_t *) {
  if (view.state == PomodoroState::Running || view.state == PomodoroState::Paused) {
    lv_obj_remove_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  PomodoroApp::finish();
}

void onFinishCancel(lv_event_t *) {
  if (view.confirm) lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
}

void onFinishConfirm(lv_event_t *) {
  onFinishCancel(nullptr);
  PomodoroApp::finish();
}

void onStepClicked(lv_event_t *event) {
  PomodoroApp::adjust(lv_event_get_current_target_obj(event) == view.more);
}

void onModeClicked(lv_event_t *event) {
  const auto mode = lv_event_get_current_target_obj(event) == view.mode_btns[1]
                        ? PomodoroMode::Countup
                        : PomodoroMode::Countdown;
  PomodoroApp::setMode(mode);
}

void onJumpToItems(lv_event_t *) {
  if (!view.tileview) return;
  auto *target = PomodoroApp::selectedItem() < 8 ? view.tiles[2] : view.tiles[3];
  if (target) {
    lv_tileview_set_tile(view.tileview, target, LV_ANIM_ON);
  }
}

void onItemCardClicked(lv_event_t *event) {
  const auto idx = static_cast<uint8_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
  if (!PomodoroApp::selectItem(idx)) {
    Toast::show("专注中暂不可切换");
    return;
  }
  if (view.tileview && view.tiles[1]) {
    lv_tileview_set_tile(view.tileview, view.tiles[1], LV_ANIM_ON);
  }
}

void onScanConfigClicked(lv_event_t *) {
  if (view.screen) {
    TimeSyncPage::open(view.screen, PomodoroApp::onItemsUpdated);
  }
}

void selectStatSlice(int8_t slice_idx) {
  if (slice_idx < 0 || static_cast<size_t>(slice_idx) >= view.slice_count) {
    view.selected_slice = -1;
    if (view.detail_pill) lv_obj_add_flag(view.detail_pill, LV_OBJ_FLAG_HIDDEN);
  } else {
    view.selected_slice = slice_idx;
    const auto &s = view.slices[slice_idx];
    const auto name = StudyService::instance().itemName(s.item_id);
    char dur[32];
    formatExactDuration(s.duration_s, dur, sizeof(dur));
    char text[96];
    std::snprintf(text, sizeof(text), "%s · %s (%ld%%)", name.text, dur, long(s.percent));
    lv_obj_set_style_bg_color(view.detail_dot, lv_color_hex(tStudyColors[s.item_id]), 0);
    lv_label_set_text(view.detail_text, text);
    lv_obj_remove_flag(view.detail_pill, LV_OBJ_FLAG_HIDDEN);
  }
  if (view.chart) lv_obj_invalidate(view.chart);
}

void onDetailRowClicked(lv_event_t *event) {
  const auto idx = static_cast<int8_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
  selectStatSlice(idx);
}

void onChartClicked(lv_event_t *) {
  if (!view.chart || view.slice_count == 0) return;
  auto *indev = lv_indev_active();
  if (!indev) return;
  lv_point_t pt{};
  lv_indev_get_point(indev, &pt);
  lv_area_t area{};
  lv_obj_get_coords(view.chart, &area);
  const float dx = float(pt.x - (area.x1 + tDonutCenterX));
  const float dy = float(pt.y - (area.y1 + tDonutCenterY));
  const float dist = std::sqrt(dx * dx + dy * dy);
  if (dist < float(tDonutRadius - tDonutWidth - 12) || dist > float(tDonutRadius + 24)) {
    return;
  }

  // 从 12 点顺时针折算到 [0, 360) 匹配对应扇区
  float deg = std::atan2(dy, dx) * 180.0f / tPi + 90.0f;
  if (deg < 0.0f) deg += 360.0f;
  for (size_t i = 0; i < view.slice_count; ++i) {
    if (deg >= float(view.slices[i].start_deg) && deg <= float(view.slices[i].end_deg)) {
      selectStatSlice(static_cast<int8_t>(i));
      return;
    }
  }
}

void onDrawDonut(lv_event_t *event) {
  auto *layer = lv_event_get_layer(event);
  auto *obj = lv_event_get_target_obj(event);
  if (!layer || !obj) return;

  lv_area_t area{};
  lv_obj_get_coords(obj, &area);
  const lv_point_t center{area.x1 + tDonutCenterX, area.y1 + tDonutCenterY};

  lv_draw_arc_dsc_t dsc;
  lv_draw_arc_dsc_init(&dsc);
  dsc.center = center;
  dsc.opa = LV_OPA_COVER;
  dsc.rounded = 0;

  // 1. 无专注记录时画灰色空圆环
  if (view.slice_count == 0 || view.total_s == 0) {
    dsc.color = lv_color_hex(currentTheme().track);
    dsc.radius = tDonutRadius;
    dsc.width = tDonutWidth;
    dsc.start_angle = 0;
    dsc.end_angle = 360;
    lv_draw_arc(layer, &dsc);
    return;
  }

  // 2. 按降序绘制各学习项扇区；选中项略微突出
  for (size_t i = 0; i < view.slice_count; ++i) {
    const auto &s = view.slices[i];
    const bool selected = (view.selected_slice == static_cast<int8_t>(i));
    dsc.color = lv_color_hex(tStudyColors[s.item_id]);
    dsc.radius = selected ? (tDonutRadius + 5) : tDonutRadius;
    dsc.width = selected ? (tDonutWidth + 4) : tDonutWidth;
    if (view.slice_count == 1) {
      dsc.start_angle = 0;
      dsc.end_angle = 360;
    } else {
      dsc.start_angle = 270 + s.start_deg;
      dsc.end_angle = 270 + s.end_deg;
    }
    lv_draw_arc(layer, &dsc);
  }
}

lv_obj_t *createStep(lv_obj_t *parent, const char *text, int32_t x) {
  auto *step = createAction(parent, text, 80, 80, onStepClicked);
  if (!step) return nullptr;
  lv_obj_set_pos(step, x, 192);
  lv_obj_add_flag(step, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  lv_obj_set_style_opa(step, LV_OPA_40, LV_STATE_DISABLED);

  auto *unit = createLabel(step, "分钟", &ui_zh_20, currentTheme().accent_soft);
  if (!unit) return nullptr;
  lv_obj_align(lv_obj_get_child(step, 0), LV_ALIGN_CENTER, 0, -13);
  lv_obj_align(unit, LV_ALIGN_CENTER, 0, 13);
  return step;
}

bool createPage0(lv_obj_t *tile) {
  const auto &theme = currentTheme();

  // 1. 顶部返回键与当前学习项胶囊（点击可直达 Page1）
  auto *back = createAction(tile, "返回", 90, 48, onBackClicked);
  if (!back) return false;
  lv_obj_set_pos(back, 24, 20);
  lv_obj_add_flag(back, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

  auto *pill = lv_button_create(tile);
  if (!pill) return false;
  styleSurface(pill, theme.card, 22);
  lv_obj_set_style_bg_color(pill, lv_color_hex(theme.button), LV_STATE_PRESSED);
  lv_obj_set_style_pad_hor(pill, 16, 0);
  lv_obj_set_style_pad_ver(pill, 8, 0);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, 44);
  lv_obj_align(pill, LV_ALIGN_TOP_MID, 16, 22);
  lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(pill, 8, 0);
  lv_obj_add_flag(pill, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  view.item_dot = lv_obj_create(pill);
  view.item_label = createLabel(pill, "", &ui_study_zh_20, theme.text);
  if (!view.item_dot || !view.item_label || !bindButtonClick(pill, onJumpToItems)) return false;
  styleSurface(view.item_dot, tStudyColors[0], LV_RADIUS_CIRCLE);
  lv_obj_set_size(view.item_dot, 12, 12);
  lv_obj_remove_flag(view.item_dot, LV_OBJ_FLAG_CLICKABLE);

  // 2. 倒计时 / 正计时分段切换（仅 Idle 状态可用）
  auto *seg = lv_obj_create(tile);
  if (!seg) return false;
  styleSurface(seg, theme.card, 19);
  lv_obj_set_size(seg, 216, 38);
  lv_obj_align(seg, LV_ALIGN_TOP_MID, 0, 76);
  lv_obj_add_flag(seg, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  constexpr const char *tModeNames[2] = {"倒计时", "正计时"};
  for (int i = 0; i < 2; ++i) {
    auto *btn = view.mode_btns[i] = createAction(seg, tModeNames[i], 102, 30, onModeClicked);
    if (!btn) return false;
    lv_obj_set_pos(btn, 4 + i * 106, 4);
    lv_obj_set_style_radius(btn, 15, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(theme.card), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(theme.accent), LV_STATE_CHECKED);
    lv_obj_set_style_opa(btn, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    auto *lbl = lv_obj_get_child(btn, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(theme.accent_soft), 0);
    lv_obj_set_style_text_color(lbl, lv_color_white(), LV_STATE_CHECKED);
  }

  // 3. 中央进度圆盘、时间与状态
  auto *dial = lv_obj_create(tile);
  if (!dial) return false;
  styleSurface(dial, theme.card, LV_RADIUS_CIRCLE);
  lv_obj_set_size(dial, 216, 216);
  lv_obj_set_pos(dial, 132, 124);
  lv_obj_remove_flag(dial, LV_OBJ_FLAG_CLICKABLE);

  auto *arc = view.arc = lv_arc_create(dial);
  if (!arc) return false;
  lv_obj_remove_style_all(arc);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(arc, 216, 216);
  lv_obj_center(arc);
  lv_arc_set_rotation(arc, 270);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 1000);
  lv_obj_set_style_arc_width(arc, 14, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, 14, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, lv_color_hex(theme.track), LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, lv_color_hex(theme.progress), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);

  view.time = createLabel(dial, "", &clock_digits_48, theme.text);
  view.status = createLabel(dial, "", &ui_zh_20, theme.accent_soft);
  if (!view.time || !view.status) return false;
  lv_obj_align(view.time, LV_ALIGN_CENTER, 0, -14);
  lv_obj_align(view.status, LV_ALIGN_CENTER, 0, 30);

  // 4. 两侧调时与下方轮数/模式提示
  view.less = createStep(tile, "-5", 22);
  view.more = createStep(tile, "+5", 378);
  view.count = createLabel(tile, "", &ui_zh_20, theme.accent_soft);
  if (!view.less || !view.more || !view.count) return false;
  lv_obj_align(view.count, LV_ALIGN_TOP_MID, 0, 350);

  // 5. 底部按钮区（Idle 单主按钮；运行/暂停/完成双按钮）
  view.secondary = createAction(tile, "结束", 148, 62, onSecondaryClicked);
  view.primary = createAction(tile, "开始专注", 268, 62, onToggleClicked);
  if (!view.secondary || !view.primary) return false;
  lv_obj_set_pos(view.secondary, 24, 388);
  lv_obj_set_pos(view.primary, 188, 388);
  lv_obj_set_style_bg_color(view.primary, lv_color_hex(theme.primary), 0);
  lv_obj_add_flag(view.secondary, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  lv_obj_add_flag(view.primary, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  view.secondary_label = lv_obj_get_child(view.secondary, 0);
  view.primary_label = lv_obj_get_child(view.primary, 0);
  return true;
}

bool createItemsPage(lv_obj_t *tile, const char *heading, size_t offset) {
  const auto &theme = currentTheme();

  // 1. 标题与右上角扫码配置直达入口
  auto *title = createLabel(tile, heading, &ui_zh_20, theme.text);
  auto *scan = createAction(tile, "扫码配置", 116, 44, onScanConfigClicked);
  if (!title || !scan) return false;
  lv_obj_set_pos(title, 28, 32);
  lv_obj_set_pos(scan, 340, 22);
  lv_obj_set_style_radius(scan, 20, 0);
  lv_obj_add_flag(scan, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

  // 2. 两列四行 8 个圆角卡片按钮，208px 宽度确保 6 个汉字稳妥单排
  for (size_t local = 0; local < 8; ++local) {
    const size_t i = offset + local;
    auto *card = view.item_cards[i] = lv_button_create(tile);
    if (!card) return false;
    styleSurface(card, theme.card, 22);
    lv_obj_set_style_bg_color(card, lv_color_hex(theme.button_pressed), LV_STATE_PRESSED);
    lv_obj_set_size(card, 208, 76);
    lv_obj_set_pos(card, 24 + int32_t(local % 2) * 224, 84 + int32_t(local / 2) * 90);
    lv_obj_add_flag(card, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    auto *dot = lv_obj_create(card);
    auto *label = view.item_card_labels[i] = createLabel(card, "", &ui_study_zh_20, theme.text);
    if (!dot || !label || !bindButtonClick(card, onItemCardClicked, reinterpret_cast<void *>(uintptr_t(i)))) {
      return false;
    }
    styleSurface(dot, tStudyColors[i], LV_RADIUS_CIRCLE);
    lv_obj_set_size(dot, 14, 14);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_set_width(label, 156);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 40, 0);
  }
  return true;
}

bool createPage2(lv_obj_t *tile) {
  const auto &theme = currentTheme();

  // 1. 内层仅纵向滚动，横向滑动自动交还 TileView 回 Page0
  auto *scroll = view.stats_scroll = lv_obj_create(tile);
  if (!scroll) return false;
  styleSurface(scroll, theme.bg, 0);
  lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
  lv_obj_set_size(scroll, 480, 480);
  lv_obj_set_pos(scroll, 0, 0);
  lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLL_MOMENTUM);
  lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_ACTIVE);
  lv_obj_set_style_bg_color(scroll, lv_color_hex(theme.button_pressed), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(scroll, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(scroll, 3, LV_PART_SCROLLBAR);
  lv_obj_remove_flag(scroll, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
  lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  lv_obj_set_style_pad_bottom(scroll, 44, 0);

  auto *title = createLabel(scroll, "学习统计", &ui_zh_20, theme.text);
  if (!title) return false;
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 22);

  // 2. 上半部分自绘圆环饼图与中心统计文字
  auto *chart = view.chart = lv_obj_create(scroll);
  if (!chart) return false;
  styleSurface(chart, 0, 0);
  lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
  lv_obj_set_size(chart, 480, 296);
  lv_obj_set_pos(chart, 0, 56);
  lv_obj_add_flag(chart, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(chart, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  lv_obj_add_flag(chart, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
  if (!lv_obj_add_event_cb(chart, onDrawDonut, LV_EVENT_DRAW_MAIN, nullptr) ||
      !bindButtonClick(chart, onChartClicked)) {
    return false;
  }

  view.chart_top = createLabel(chart, "今日专注", &ui_zh_20, theme.accent_soft);
  view.chart_total = createLabel(chart, "暂无专注记录", &ui_zh_20, theme.text);
  if (!view.chart_top || !view.chart_total) return false;
  lv_obj_align(view.chart_top, LV_ALIGN_CENTER, 0, -16);
  lv_obj_align(view.chart_total, LV_ALIGN_CENTER, 0, 14);

  for (size_t i = 0; i < tStudyItemCount; ++i) {
    auto *lbl = view.slice_labels[i] = createLabel(chart, "", &ui_study_zh_20, theme.text);
    if (!lbl) return false;
    lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
  }

  // 3. 选中扇区精确时长胶囊（使用 GB2312 字库，兼容全部自定义项目名）
  auto *pill = view.detail_pill = lv_obj_create(scroll);
  if (!pill) return false;
  styleSurface(pill, theme.card, 18);
  lv_obj_set_style_pad_hor(pill, 16, 0);
  lv_obj_set_style_pad_ver(pill, 8, 0);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, 40);
  lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 356);
  lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(pill, 8, 0);
  lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
  view.detail_dot = lv_obj_create(pill);
  view.detail_text = createLabel(pill, "", &ui_study_zh_20, theme.text);
  if (!view.detail_dot || !view.detail_text) return false;
  styleSurface(view.detail_dot, tStudyColors[0], LV_RADIUS_CIRCLE);
  lv_obj_set_size(view.detail_dot, 12, 12);
  lv_obj_remove_flag(view.detail_dot, LV_OBJ_FLAG_CLICKABLE);

  // 4. 下半部分降序学习明细容器
  auto *list = view.detail_list = lv_obj_create(scroll);
  if (!list) return false;
  styleSurface(list, 0, 0);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_size(list, 480, LV_SIZE_CONTENT);
  lv_obj_set_pos(list, 0, 408);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(list, 24, 0);
  lv_obj_set_style_pad_row(list, 10, 0);
  lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  return true;
}

bool createNavAndConfirm() {
  const auto &theme = currentTheme();

  // 1. 底部四点页面指示器，滑动时渐显、停稳后自动渐隐
  auto *bar = view.nav_bar = lv_obj_create(view.screen);
  if (!bar) return false;
  styleSurface(bar, 0, 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
  lv_obj_set_size(bar, LV_SIZE_CONTENT, 10);
  lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -10);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(bar, 8, 0);
  for (int i = 0; i < 4; ++i) {
    auto *dot = view.nav_dots[i] = lv_obj_create(bar);
    if (!dot) return false;
    styleSurface(dot, theme.nav_indicator, 3);
    lv_obj_set_size(dot, i == 1 ? 24 : 8, 6);
    lv_obj_set_style_bg_opa(dot, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
  }

  // 2. 结束专注二次确认遮罩，挂在屏顶阻止误划
  view.confirm = lv_obj_create(view.screen);
  if (!view.confirm) return false;
  styleSurface(view.confirm, theme.bg, 0);
  lv_obj_set_style_bg_opa(view.confirm, LV_OPA_90, 0);
  lv_obj_set_size(view.confirm, 480, 480);
  lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
  auto *title = createLabel(view.confirm, "结束本次专注并记录？", &ui_zh_20, theme.text);
  auto *cancel = createAction(view.confirm, "取消", 144, 60, onFinishCancel);
  auto *yes = createAction(view.confirm, "结束", 144, 60, onFinishConfirm);
  if (!title || !cancel || !yes) return false;
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -46);
  lv_obj_set_pos(cancel, 88, 250);
  lv_obj_set_pos(yes, 248, 250);
  lv_obj_set_style_bg_color(yes, lv_color_hex(theme.primary), 0);
  return true;
}

}

bool PomodoroPage::toggleIfOpen() {
  if (!view.screen) return false;
  if (view.confirm && !lv_obj_has_flag(view.confirm, LV_OBJ_FLAG_HIDDEN)) return true;
  onToggleClicked(nullptr);
  return true;
}

bool PomodoroPage::back() {
  if (!view.screen) return false;
  if (view.confirm && !lv_obj_has_flag(view.confirm, LV_OBJ_FLAG_HIDDEN)) {
    onFinishCancel(nullptr);
    return true;
  }
  if (view.tileview && lv_tileview_get_tile_active(view.tileview) != view.tiles[1]) {
    lv_tileview_set_tile(view.tileview, view.tiles[1], LV_ANIM_ON);
    return true;
  }
  return false;
}

lv_obj_t *PomodoroPage::create() {
  // 1. 防止重复打开覆盖活跃控件
  if (view.screen) return nullptr;
  auto *screen = view.screen = lv_obj_create(nullptr);
  if (!screen) return nullptr;
  styleSurface(screen, currentTheme().bg, 0);
  if (!lv_obj_add_event_cb(screen, onDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(screen);
    view = {};
    return nullptr;
  }

  // 2. 创建四页水平 TileView（统计 / 专注 / 学习项 1-8 / 学习项 9-16），保留默认布局样式
  auto *tv = view.tileview = lv_tileview_create(screen);
  if (!tv) {
    lv_obj_delete(screen);
    return nullptr;
  }
  lv_obj_set_pos(tv, 0, 0);
  lv_obj_set_size(tv, 480, 480);
  lv_obj_set_style_bg_opa(tv, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(tv, 0, 0);
  lv_obj_set_style_pad_all(tv, 0, 0);
  lv_obj_set_style_radius(tv, 0, 0);
  lv_obj_add_flag(tv, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);

  const auto both_hor = static_cast<lv_dir_t>(LV_DIR_LEFT | LV_DIR_RIGHT);
  view.tiles[0] = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT);
  view.tiles[1] = lv_tileview_add_tile(tv, 1, 0, both_hor);
  view.tiles[2] = lv_tileview_add_tile(tv, 2, 0, both_hor);
  view.tiles[3] = lv_tileview_add_tile(tv, 3, 0, LV_DIR_LEFT);
  if (!view.tiles[0] || !view.tiles[1] || !view.tiles[2] || !view.tiles[3]) {
    lv_obj_delete(screen);
    return nullptr;
  }
  for (auto *tile : view.tiles) {
    lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tile, 0, 0);
    lv_obj_set_style_pad_all(tile, 0, 0);
    lv_obj_set_style_radius(tile, 0, 0);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
  }

  // 3. 填充四页与导航确认层，默认定位中间 Page0
  view.selected_slice = -1;
  if (!createPage2(view.tiles[0]) || !createPage0(view.tiles[1]) ||
      !createItemsPage(view.tiles[2], "学习项目 1/2", 0) ||
      !createItemsPage(view.tiles[3], "学习项目 2/2", 8) || !createNavAndConfirm()) {
    lv_obj_delete(screen);
    return nullptr;
  }
  for (auto code : {LV_EVENT_SCROLL_BEGIN, LV_EVENT_SCROLL, LV_EVENT_SCROLL_END, LV_EVENT_VALUE_CHANGED}) {
    if (!lv_obj_add_event_cb(tv, onTileEvent, code, nullptr)) {
      lv_obj_delete(screen);
      return nullptr;
    }
  }
  lv_obj_update_layout(tv);
  lv_tileview_set_tile(tv, view.tiles[1], LV_ANIM_OFF);
  updateNavIndicator();
  return screen;
}

void PomodoroPage::refresh(const PomodoroTimer &timer) {
  if (!view.screen) return;

  // 1. 更新当前选中学习项与模式分段状态
  const uint8_t item_id = PomodoroApp::selectedItem();
  const auto item_name = StudyService::instance().itemName(item_id);
  lv_obj_set_style_bg_color(view.item_dot, lv_color_hex(tStudyColors[item_id]), 0);
  updateText(view.item_label, item_name.text);

  const bool idle = timer.state() == PomodoroState::Idle;
  const bool countup = timer.mode() == PomodoroMode::Countup;
  for (int i = 0; i < 2; ++i) {
    const bool selected = (i == (countup ? 1 : 0));
    lv_obj_set_state(view.mode_btns[i], LV_STATE_CHECKED, selected);
    lv_obj_set_state(lv_obj_get_child(view.mode_btns[i], 0), LV_STATE_CHECKED, selected);
    lv_obj_set_state(view.mode_btns[i], LV_STATE_DISABLED, !idle);
  }

  // 2. 更新表盘时间（正计时超过 1 小时自动切 36px 显示 H:MM:SS）与进度环
  const uint32_t seconds = timer.displaySeconds();
  const bool need_small = seconds >= 3600;
  if (need_small != view.time_small_font) {
    view.time_small_font = need_small;
    lv_obj_set_style_text_font(view.time, need_small ? &clock_digits_36 : &clock_digits_48, 0);
  }
  char text[64];
  if (need_small) {
    std::snprintf(text, sizeof(text), "%u:%02u:%02u", unsigned(seconds / 3600),
                  unsigned((seconds % 3600) / 60), unsigned(seconds % 60));
  } else {
    std::snprintf(text, sizeof(text), "%02u:%02u", unsigned(seconds / 60), unsigned(seconds % 60));
  }
  updateText(view.time, text);
  lv_arc_set_value(view.arc, timer.arcValue());

  // 3. 更新状态文字、轮次与底部主次按钮布局
  static constexpr struct {
    const char *status;
    const char *primary;
    const char *secondary;
  } tLabels[] = {
    {"准备专注", "开始专注", ""},
    {"专注中", "暂停", "结束"},
    {"已暂停", "继续", "结束"},
    {"本轮完成", "下一轮", "完成"},
  };
  const auto &labels = tLabels[static_cast<unsigned>(timer.state())];
  updateText(view.status, labels.status);
  updateText(view.primary_label, labels.primary);
  if (labels.secondary[0]) {
    updateText(view.secondary_label, labels.secondary);
  }

  if (countup) {
    updateText(view.count, "正计时");
  } else {
    std::snprintf(text, sizeof(text), "已完成 %lu 轮", static_cast<unsigned long>(timer.completedCount()));
    updateText(view.count, text);
  }

  view.state = timer.state();
  if (idle) {
    lv_obj_add_flag(view.secondary, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(view.primary, 300, 62);
    lv_obj_set_pos(view.primary, 90, 388);
  } else {
    lv_obj_remove_flag(view.secondary, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(view.primary, 268, 62);
    lv_obj_set_pos(view.primary, 188, 388);
  }

  // 4. 仅倒计时空闲时显示调时按钮；非运行/暂停自动收起结束确认层
  const bool show_step = !countup && idle;
  lv_obj_set_flag(view.less, LV_OBJ_FLAG_HIDDEN, !show_step);
  lv_obj_set_flag(view.more, LV_OBJ_FLAG_HIDDEN, !show_step);
  lv_obj_set_state(view.less, LV_STATE_DISABLED, timer.durationMinutes() <= PomodoroTimer::tMinMinutes);
  lv_obj_set_state(view.more, LV_STATE_DISABLED, timer.durationMinutes() >= PomodoroTimer::tMaxMinutes);
  const bool active = view.state == PomodoroState::Running || view.state == PomodoroState::Paused;
  if (!active && view.confirm) {
    lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
  }
}

void PomodoroPage::refreshItems() {
  if (!view.screen) return;
  const auto &theme = currentTheme();
  const auto items = StudyService::instance().items();
  const uint8_t selected = PomodoroApp::selectedItem();

  for (size_t i = 0; i < tStudyItemCount; ++i) {
    updateText(view.item_card_labels[i], items.items[i].text);
    const bool active = (i == selected);
    lv_obj_set_style_bg_color(view.item_cards[i], lv_color_hex(active ? theme.button : theme.card), 0);
    lv_obj_set_style_border_width(view.item_cards[i], active ? 3 : 1, 0);
    lv_obj_set_style_border_color(view.item_cards[i],
                                  lv_color_hex(active ? tStudyColors[i] : theme.card_border), 0);
    lv_obj_set_style_border_opa(view.item_cards[i], LV_OPA_COVER, 0);
  }
}

void PomodoroPage::refreshStats() {
  if (!view.screen || !view.chart || !view.detail_list) return;
  const auto &theme = currentTheme();
  const auto items = StudyService::instance().items();
  const auto stats = StudyService::instance().stats();

  // 1. 收集有效项目并按时长降序排序
  view.slice_count = 0;
  view.total_s = 0;
  for (uint8_t i = 0; i < tStudyItemCount; ++i) {
    if (stats.durations_s[i] > 0) {
      view.slices[view.slice_count++] = {i, stats.durations_s[i], 0, 0, 0};
      view.total_s += stats.durations_s[i];
    }
  }
  std::sort(view.slices, view.slices + view.slice_count,
            [](const StatSlice &a, const StatSlice &b) {
              return a.duration_s != b.duration_s ? a.duration_s > b.duration_s : a.item_id < b.item_id;
            });

  // 2. 分配严格闭合的 360° 扇区角与占比，更新中心总时长与环外标签（>=12%）
  for (auto *lbl : view.slice_labels) {
    lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
  }
  if (view.slice_count == 0 || view.total_s == 0) {
    lv_obj_add_flag(view.chart_top, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_font(view.chart_total, &ui_zh_20, 0);
    lv_obj_set_style_text_color(view.chart_total, lv_color_hex(theme.accent_soft), 0);
    updateText(view.chart_total, "暂无专注记录");
    lv_obj_align(view.chart_total, LV_ALIGN_CENTER, 0, 0);
    view.selected_slice = -1;
    lv_obj_add_flag(view.detail_pill, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_remove_flag(view.chart_top, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_font(view.chart_total, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(view.chart_total, lv_color_hex(theme.text), 0);
    char total_buf[32];
    formatShortDuration(view.total_s, total_buf, sizeof(total_buf));
    updateText(view.chart_total, total_buf);
    lv_obj_align(view.chart_top, LV_ALIGN_CENTER, 0, -16);
    lv_obj_align(view.chart_total, LV_ALIGN_CENTER, 0, 14);

    int32_t cur_deg = 0;
    uint32_t acc_s = 0;
    for (size_t i = 0; i < view.slice_count; ++i) {
      auto &s = view.slices[i];
      acc_s += s.duration_s;
      s.start_deg = cur_deg;
      int32_t next_deg = (i + 1 == view.slice_count)
                             ? 360
                             : static_cast<int32_t>((uint64_t(acc_s) * 360ULL + view.total_s / 2) / view.total_s);
      if (next_deg <= cur_deg && i + 1 < view.slice_count) {
        next_deg = std::min<int32_t>(359, cur_deg + 2);
      }
      s.end_deg = next_deg;
      cur_deg = next_deg;
      s.percent = static_cast<int32_t>((uint64_t(s.duration_s) * 100ULL + view.total_s / 2) / view.total_s);
      if (s.percent == 0) s.percent = 1;

      if (s.duration_s * 100ULL >= view.total_s * 12ULL) {
        auto *lbl = view.slice_labels[i];
        lv_label_set_text(lbl, items.items[s.item_id].text);
        lv_obj_remove_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(lbl);
        const int32_t lw = lv_obj_get_width(lbl);
        const int32_t lh = lv_obj_get_height(lbl);
        const float mid_deg = float(s.start_deg + s.end_deg) * 0.5f;
        const float rad = (mid_deg - 90.0f) * tPi / 180.0f;
        const float cos_a = std::cos(rad);
        const float sin_a = std::sin(rad);
        const float anchor_x = float(tDonutCenterX) + (tDonutRadius + 16) * cos_a;
        const float anchor_y = float(tDonutCenterY) + (tDonutRadius + 16) * sin_a;
        int32_t x = static_cast<int32_t>(anchor_x) - lw / 2;
        if (cos_a > 0.25f) x = static_cast<int32_t>(anchor_x);
        else if (cos_a < -0.25f) x = static_cast<int32_t>(anchor_x) - lw;
        int32_t y = static_cast<int32_t>(anchor_y) - lh / 2;
        x = std::clamp<int32_t>(x, 10, 470 - lw);
        y = std::clamp<int32_t>(y, 4, 292 - lh);
        lv_obj_set_pos(lbl, x, y);
      }
    }
    if (view.selected_slice >= static_cast<int8_t>(view.slice_count)) {
      view.selected_slice = -1;
      lv_obj_add_flag(view.detail_pill, LV_OBJ_FLAG_HIDDEN);
    } else if (view.selected_slice >= 0) {
      selectStatSlice(view.selected_slice);
    }
  }
  lv_obj_invalidate(view.chart);

  // 3. 重建降序学习明细行，仅展示时长 > 0 的学习项
  lv_obj_clean(view.detail_list);
  for (size_t i = 0; i < view.slice_count; ++i) {
    const auto &s = view.slices[i];
    auto *row = lv_button_create(view.detail_list);
    if (!row) break;
    styleSurface(row, theme.card, 18);
    lv_obj_set_style_bg_color(row, lv_color_hex(theme.button), LV_STATE_PRESSED);
    lv_obj_set_size(row, 432, 62);
    lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
    lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_CHAIN_VER);

    auto *dot = lv_obj_create(row);
    auto *name = createLabel(row, "", &ui_study_zh_20, theme.text);
    char dur_buf[32];
    formatExactDuration(s.duration_s, dur_buf, sizeof(dur_buf));
    char meta[48];
    std::snprintf(meta, sizeof(meta), "%s  %ld%%", dur_buf, long(s.percent));
    auto *right = createLabel(row, "", &ui_zh_20, theme.accent_soft);
    if (!dot || !name || !right ||
        !bindButtonClick(row, onDetailRowClicked, reinterpret_cast<void *>(uintptr_t(i)))) {
      break;
    }
    styleSurface(dot, tStudyColors[s.item_id], LV_RADIUS_CIRCLE);
    lv_obj_set_size(dot, 14, 14);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 18, 0);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);

    lv_label_set_text(name, items.items[s.item_id].text);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 44, 0);
    lv_label_set_text(right, meta);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, -18, 0);
  }
}

}
