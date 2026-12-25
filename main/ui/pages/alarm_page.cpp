#include "ui/pages/alarm_page.hpp"

#include <cstdio>
#include <cstring>

#include "apps/alarm/alarm_app.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/alarm_edit_page.hpp"

namespace t_lucky {
namespace {

struct Row {
  lv_obj_t *card;
  lv_obj_t *digits;
  lv_obj_t *repeat;
  lv_obj_t *toggle;
  unsigned index;
};

struct AlarmView {
  lv_obj_t *screen;
  lv_obj_t *add;
  lv_obj_t *hint;
  lv_obj_t *empty;
  lv_obj_t *list;
  lv_timer_t *timer;
  unsigned count;
  Row rows[tMaxAlarms];
};

AlarmView view{};

void onDeleted(lv_event_t *) {
  if (view.timer) {
    lv_timer_delete(view.timer);
  }
  view = {};
}

void onRefresh(lv_timer_t *) {
  AlarmApp::refresh();
}

void onAdd(lv_event_t *) {
  AlarmApp::edit(view.count);
}

void onEdit(lv_event_t *event) {
  auto *row = static_cast<Row *>(lv_event_get_user_data(event));
  AlarmApp::edit(row->index);
}

void onToggle(lv_event_t *event) {
  const auto *row = static_cast<Row *>(lv_event_get_user_data(event));
  AlarmApp::toggle(row->index, lv_obj_has_state(row->toggle, LV_STATE_CHECKED));
}

bool createRow(Row &row, unsigned index) {
  // 1. 整张卡片进入编辑，开关单独接收事件
  const auto &theme = currentTheme();
  row.index = index;
  row.card = lv_button_create(view.list);
  if (!row.card) {
    return false;
  }
  styleSurface(row.card, theme.card, 24);
  lv_obj_set_style_bg_color(row.card, lv_color_hex(theme.button), LV_STATE_PRESSED);
  lv_obj_set_size(row.card, 416, 96);
  lv_obj_set_y(row.card, index * 108);
  if (!bindButtonClick(row.card, onEdit, &row)) {
    return false;
  }
  row.digits = createLabel(row.card, "", &clock_digits_36, theme.text);
  row.repeat = createLabel(row.card, "", &ui_zh_20, theme.accent_soft);
  row.toggle = lv_switch_create(row.card);
  if (!row.digits || !row.repeat || !row.toggle) {
    return false;
  }

  // 2. 让时间和重复规则共用左边距，开关扩大触摸范围
  lv_obj_set_pos(row.digits, 22, 16);
  lv_obj_set_pos(row.repeat, 24, 60);
  auto *toggle = row.toggle;
  lv_obj_set_size(toggle, 72, 40);
  lv_obj_align(toggle, LV_ALIGN_RIGHT_MID, -24, 0);
  lv_obj_set_ext_click_area(toggle, 8);
  lv_obj_remove_flag(toggle, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_set_style_bg_color(toggle, lv_color_hex(theme.track), 0);
  lv_obj_set_style_bg_color(toggle, lv_color_hex(theme.switch_on), uint32_t(LV_PART_INDICATOR) | LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(toggle, lv_color_white(), LV_PART_KNOB);
  lv_obj_set_style_pad_all(toggle, -4, LV_PART_KNOB);
  return lv_obj_add_event_cb(toggle, onToggle, LV_EVENT_VALUE_CHANGED, &row);
}

void updateRow(Row &row, const Alarm &alarm) {
  // 1. 显示时间和按周一到周日排列的重复规则
  char text[48];
  std::snprintf(text, sizeof(text), "%02u:%02u", unsigned(alarm.hour), unsigned(alarm.minute));
  setLabelText(row.digits, text);
  if (!alarm.weekdays || alarm.weekdays == 127) {
    setLabelText(row.repeat, alarm.weekdays ? "每天" : "仅一次");
  } else {
    constexpr const char *tDays[] = {"一", "二", "三", "四", "五", "六", "日"};
    std::strcpy(text, "周");
    for (int i = 0; i < 7; ++i) {
      if (alarm.weekdays & (1 << ((i + 1) % 7))) {
        std::strcat(text, tDays[i]);
      }
    }
    setLabelText(row.repeat, text);
  }

  // 2. 后台触发过的一次性闹钟自动变灰
  lv_obj_set_state(row.toggle, LV_STATE_CHECKED, alarm.enabled);
  lv_obj_set_state(row.digits, LV_STATE_DISABLED, !alarm.enabled);
}

}

lv_obj_t *AlarmPage::create() {
  // 1. 创建导航、动态提示和空列表
  if (view.screen) {
    return nullptr;
  }
  view.screen = createAppScreen("闹钟", onDeleted);
  if (!view.screen) {
    return nullptr;
  }
  const auto &theme = currentTheme();
  view.add = createAction(view.screen, "添加", 90, 48, onAdd);
  view.hint = createLabel(view.screen, "", &ui_zh_20, theme.accent_soft);
  view.empty = createLabel(view.screen, "还没有闹钟", &ui_zh_20, theme.text);
  view.list = lv_obj_create(view.screen);
  view.timer = lv_timer_create(onRefresh, 1000, nullptr);
  if (!view.add || !view.hint || !view.empty || !view.list || !view.timer) {
    lv_obj_delete(view.screen);
    return nullptr;
  }
  lv_obj_set_pos(view.add, 366, 24);
  lv_obj_set_style_opa(view.add, LV_OPA_40, LV_STATE_DISABLED);
  lv_obj_align(view.hint, LV_ALIGN_TOP_MID, 0, 88);
  lv_obj_align(view.empty, LV_ALIGN_CENTER, 0, 20);

  // 2. 仅列表允许纵向滚动，五个槽位固定，刷新不重建按钮
  styleSurface(view.list, theme.bg, 0);
  lv_obj_set_pos(view.list, 32, 132);
  lv_obj_set_size(view.list, 424, 312);
  lv_obj_add_flag(view.list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(view.list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(view.list, LV_SCROLLBAR_MODE_ACTIVE);
  for (unsigned i = 0; i < tMaxAlarms; ++i) {
    if (!createRow(view.rows[i], i)) {
      lv_obj_delete(view.screen);
      return nullptr;
    }
    lv_obj_set_style_text_color(view.rows[i].digits, lv_color_hex(theme.text_muted), LV_STATE_DISABLED);
  }
  return view.screen;
}

void AlarmPage::showDistance(lv_obj_t *label, uint32_t now, uint32_t target) {
  // 1. 无时间、无目标与最后一分钟分别显示
  if (!now || !target || target <= now) {
    setLabelText(label, !now ? "请先扫码校时" : "暂无启用的闹钟");
    return;
  }
  const auto left = target - now;
  if (left < 60) {
    setLabelText(label, "距离下次响铃不到 1 分钟");
    return;
  }

  // 2. 隐去零小时，长距离按小时显示
  char text[96];
  if (left < 3600) {
    std::snprintf(text, sizeof(text), "距离下次响铃还有 %u 分钟", unsigned(left / 60));
  } else {
    std::snprintf(text, sizeof(text), "距离下次响铃还有 %u 小时 %u 分钟",
                  unsigned(left / 3600), unsigned(left / 60 % 60));
  }
  setLabelText(label, text);
}

void AlarmPage::refresh(const AlarmSnapshot &snapshot, uint32_t now) {
  // 1. 编辑时也保持列表同步，草稿另存
  const auto &list = snapshot.list;
  view.count = list.count;
  lv_obj_set_state(view.add, LV_STATE_DISABLED, list.count == tMaxAlarms || !now || !snapshot.ready);
  lv_obj_set_flag(view.list, LV_OBJ_FLAG_HIDDEN, !list.count);
  lv_obj_set_flag(view.empty, LV_OBJ_FLAG_HIDDEN, list.count);
  for (unsigned i = 0; i < tMaxAlarms; ++i) {
    auto &row = view.rows[i];
    lv_obj_set_flag(row.card, LV_OBJ_FLAG_HIDDEN, i >= list.count);
    if (i < list.count) {
      updateRow(row, list.items[i]);
    }
  }

  // 2. 显示最近目标或异常状态
  if (!snapshot.saved) {
    setLabelText(view.hint, "保存失败，正在重试");
  } else if (now && !snapshot.ready) {
    setLabelText(view.hint, "闹钟暂不可用");
  } else if (now && !list.count) {
    setLabelText(view.hint, "点击添加设置闹钟");
  } else {
    showDistance(view.hint, now, AlarmScheduler::earliest(list, now));
  }
  AlarmEditPage::refresh(now);
}

bool AlarmPage::edit(unsigned index, const Alarm &alarm, bool add) {
  return AlarmEditPage::open(view.screen, index, alarm, add);
}

}
