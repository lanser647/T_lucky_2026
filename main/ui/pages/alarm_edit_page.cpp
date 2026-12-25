#include "ui/pages/alarm_edit_page.hpp"

#include "apps/alarm/alarm_app.hpp"
#include "modules/audio/sound_service.hpp"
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
  lv_obj_t *tones[2];
  unsigned index;
  Alarm draft;
};

Editor editor{};

void onDeleted(lv_event_t *) {
  SoundService::instance().stopPreview();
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

void onTone(lv_event_t *event) {
  const auto *target = lv_event_get_current_target_obj(event);
  editor.draft.tone = target == editor.tones[0] ? AlarmTone::Gentle : AlarmTone::Energetic;
  AlarmApp::refresh();
  SoundService::instance().previewTone(editor.draft.tone);
}

bool createEditor(bool add) {
  // 1. 顶部取消只销毁草稿
  const auto &theme = currentTheme();
  auto *layer = editor.layer;
  auto *cancel = createAction(layer, "取消", 90, 48, onCancel);
  auto *title = createLabel(layer, add ? "添加闹钟" : "编辑闹钟", &ui_zh_20, theme.text);
  editor.hint = createLabel(layer, "", &ui_zh_20, theme.accent_soft);
  if (!cancel || !title || !editor.hint) {
    return false;
  }
  lv_obj_set_pos(cancel, 24, 24);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 48 - ui_zh_20.line_height / 2);
  lv_obj_align(editor.hint, LV_ALIGN_TOP_MID, 0, 356);

  // 2. 复用倒计时滚轮，按周一到周日显示星期
  editor.hour = createTimeRoller(layer, true, editor.draft.hour, onChange);
  editor.minute = createTimeRoller(layer, false, editor.draft.minute, onChange);
  auto *colon = createLabel(layer, ":", &clock_digits_48, theme.text);
  if (!editor.hour || !editor.minute || !colon) {
    return false;
  }
  lv_obj_set_pos(editor.hour, 106, 78);
  lv_obj_set_pos(editor.minute, 266, 78);
  lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, 133);
  constexpr const char *tDays[] = {"一", "二", "三", "四", "五", "六", "日"};
  for (int i = 0; i < 7; ++i) {
    auto *day = editor.days[i] = createAction(layer, tDays[i], 48, 48, onDay);
    if (!day) {
      return false;
    }
    lv_obj_set_pos(day, 36 + i * 60, 246);
    lv_obj_set_style_radius(day, 24, 0);
    lv_obj_set_style_bg_color(day, lv_color_hex(theme.accent), LV_STATE_CHECKED);
    lv_obj_set_style_text_color(lv_obj_get_child(day, 0), lv_color_white(), LV_STATE_CHECKED);
  }

  // 3. 铃声分段选择：轻柔 / 激昂，点击即时试听
  auto *segment = lv_obj_create(layer);
  if (!segment) {
    return false;
  }
  styleSurface(segment, theme.card, 22);
  lv_obj_set_size(segment, 240, 44);
  lv_obj_set_pos(segment, 120, 304);
  constexpr const char *tToneLabels[2] = {"轻柔", "激昂"};
  for (int i = 0; i < 2; ++i) {
    auto *option = editor.tones[i] = createAction(segment, tToneLabels[i], 114, 36, onTone);
    if (!option) {
      return false;
    }
    lv_obj_set_pos(option, 4 + i * 118, 4);
    lv_obj_set_style_radius(option, 18, 0);
    lv_obj_set_style_bg_color(option, lv_color_hex(theme.card), 0);
    lv_obj_set_style_bg_color(option, lv_color_hex(theme.button), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(option, lv_color_hex(theme.accent), LV_STATE_CHECKED);
    auto *label = lv_obj_get_child(option, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(theme.accent_soft), 0);
    lv_obj_set_style_text_color(label, lv_color_white(), LV_STATE_CHECKED);
  }

  // 4. 新建只显示保存，已有记录可删除
  editor.save = createAction(layer, "保存", add ? 432 : 268, 64, onSave);
  if (!editor.save) {
    return false;
  }
  lv_obj_set_pos(editor.save, add ? 24 : 188, 392);
  lv_obj_set_style_bg_color(editor.save, lv_color_hex(theme.primary), 0);
  lv_obj_set_style_opa(editor.save, LV_OPA_40, LV_STATE_DISABLED);
  if (!add) {
    auto *remove = createAction(layer, "删除", 148, 64, onRemove);
    if (!remove) {
      return false;
    }
    lv_obj_set_pos(remove, 24, 392);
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
  styleSurface(editor.layer, currentTheme().bg, 0);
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

  // 1. 同步星期和铃声分段选中态
  for (int i = 0; i < 7; ++i) {
    const bool selected = editor.draft.weekdays & (1U << ((i + 1) % 7));
    lv_obj_set_state(editor.days[i], LV_STATE_CHECKED, selected);
    lv_obj_set_state(lv_obj_get_child(editor.days[i], 0), LV_STATE_CHECKED, selected);
  }
  const bool gentle = editor.draft.tone == AlarmTone::Gentle;
  for (int i = 0; i < 2; ++i) {
    const bool selected = (i == 0) == gentle;
    lv_obj_set_state(editor.tones[i], LV_STATE_CHECKED, selected);
    lv_obj_set_state(lv_obj_get_child(editor.tones[i], 0), LV_STATE_CHECKED, selected);
  }

  // 2. 预览保存后的下一次响铃
  auto preview = editor.draft;
  const bool valid = AlarmScheduler::prepare(preview, now);
  lv_obj_set_state(editor.save, LV_STATE_DISABLED, !valid);
  AlarmPage::showDistance(editor.hint, now, valid ? AlarmScheduler::next(preview, now) : 0);
}

}
