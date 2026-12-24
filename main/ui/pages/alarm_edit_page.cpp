#include "ui/pages/alarm_edit_page.hpp"

#include "apps/alarm/alarm_app.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/alarm_page.hpp"

namespace t_lucky {
namespace {

struct Editor {
  lv_obj_t *layer;
  lv_obj_t *hour;
  lv_obj_t *minute;
  lv_obj_t *hint;
  lv_obj_t *save;
  lv_obj_t *days[7];
  unsigned index;
  Alarm draft;
};

Editor editor{};

void onDeleted(lv_event_t *) {
  editor = {};
}

void onCancel(lv_event_t *) {
  lv_obj_delete(editor.layer);
}

void onSave(lv_event_t *) {
  if (AlarmApp::save(editor.index, editor.draft)) {
    lv_obj_delete(editor.layer);
  } else {
    setLabelText(editor.hint, "保存失败");
  }
}

void onRemove(lv_event_t *) {
  if (AlarmApp::remove(editor.index)) {
    lv_obj_delete(editor.layer);
  }
}

void onChange(lv_event_t *) {
  editor.draft.hour = lv_roller_get_selected(editor.hour);
  editor.draft.minute = lv_roller_get_selected(editor.minute);
  AlarmApp::refresh();
}

void onDay(lv_event_t *event) {
  for (int i = 0; i < 7; ++i) {
    auto *day = editor.days[i];
    if (lv_event_get_current_target_obj(event) == day) {
      editor.draft.weekdays ^= 1U << ((i + 1) % 7);
      AlarmApp::refresh();
      return;
    }
  }
}

bool createEditor(bool add) {
  // 1. 顶部取消只销毁草稿
  auto *layer = editor.layer;
  auto *cancel = createAction(layer, "取消", 90, 48, onCancel);
  auto *title = createLabel(layer, add ? "添加闹钟" : "编辑闹钟", &ui_zh_20, tTextColor);
  editor.hint = createLabel(layer, "", &ui_zh_20, tAccentColor);
  if (!cancel || !title || !editor.hint) {
    return false;
  }
  lv_obj_set_pos(cancel, 24, 24);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 48 - ui_zh_20.line_height / 2);
  lv_obj_align(editor.hint, LV_ALIGN_TOP_MID, 0, 340);

  // 2. 复用倒计时滚轮，按周一到周日显示星期
  editor.hour = createTimeRoller(layer, true, editor.draft.hour, onChange);
  editor.minute = createTimeRoller(layer, false, editor.draft.minute, onChange);
  auto *colon = createLabel(layer, ":", &clock_digits_48, tTextColor);
  if (!editor.hour || !editor.minute || !colon) {
    return false;
  }
  lv_obj_set_pos(editor.hour, 106, 88);
  lv_obj_set_pos(editor.minute, 266, 88);
  lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, 143);
  constexpr const char *tDays[] = {"一", "二", "三", "四", "五", "六", "日"};
  for (int i = 0; i < 7; ++i) {
    auto *day = editor.days[i] = createAction(layer, tDays[i], 48, 48, onDay);
    if (!day) {
      return false;
    }
    lv_obj_set_pos(day, 36 + i * 60, 270);
    lv_obj_set_style_radius(day, 24, 0);
    lv_obj_set_style_bg_color(day, lv_color_hex(tAccentColor), LV_STATE_CHECKED);
    lv_obj_set_style_text_color(lv_obj_get_child(day, 0), lv_color_white(), LV_STATE_CHECKED);
  }

  // 3. 新建只显示保存，已有记录可删除
  editor.save = createAction(layer, "保存", add ? 432 : 268, 66, onSave);
  if (!editor.save) {
    return false;
  }
  lv_obj_set_pos(editor.save, add ? 24 : 188, 390);
  lv_obj_set_style_bg_color(editor.save, lv_color_hex(0xDCA8B5), 0);
  lv_obj_set_style_opa(editor.save, LV_OPA_40, LV_STATE_DISABLED);
  if (!add) {
    auto *remove = createAction(layer, "删除", 148, 66, onRemove);
    if (!remove) {
      return false;
    }
    lv_obj_set_pos(remove, 24, 390);
  }
  return true;
}

}

bool AlarmEditPage::cancel() {
  if (!editor.layer) return false;
  onCancel(nullptr);
  return true;
}

bool AlarmEditPage::open(lv_obj_t *parent, unsigned index, const Alarm &alarm, bool add) {
  // 1. 复制配置，底层列表和滚动位置不变
  if (editor.layer) {
    return false;
  }
  editor.layer = lv_obj_create(parent);
  if (!editor.layer) {
    return false;
  }
  editor.index = index;
  editor.draft = alarm;
  styleSurface(editor.layer, tBackgroundColor, 0);
  lv_obj_set_size(editor.layer, 480, 480);
  lv_obj_add_flag(editor.layer, LV_OBJ_FLAG_PRESS_LOCK);

  // 2. 草稿指针随图层销毁
  if (!lv_obj_add_event_cb(editor.layer, onDeleted, LV_EVENT_DELETE, nullptr) || !createEditor(add)) {
    lv_obj_delete(editor.layer);
    editor = {};
    return false;
  }
  return true;
}

void AlarmEditPage::refresh(uint32_t now) {
  if (!editor.layer) {
    return;
  }

  // 1. 星期按钮顺序与位掩码相差一天
  for (int i = 0; i < 7; ++i) {
    const bool selected = editor.draft.weekdays & (1U << ((i + 1) % 7));
    lv_obj_set_state(editor.days[i], LV_STATE_CHECKED, selected);
    lv_obj_set_state(lv_obj_get_child(editor.days[i], 0), LV_STATE_CHECKED, selected);
  }

  // 2. 预览保存后的下一次响铃
  auto preview = editor.draft;
  const bool valid = AlarmScheduler::prepare(preview, now);
  lv_obj_set_state(editor.save, LV_STATE_DISABLED, !valid);
  AlarmPage::showDistance(editor.hint, now, valid ? AlarmScheduler::next(preview, now) : 0);
}

}
