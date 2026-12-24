#pragma once

#include "lvgl.h"

namespace t_lucky {

constexpr uint32_t tBackgroundColor = 0xF8EFED;
constexpr uint32_t tClockCardColor = 0xFFFBFA;
constexpr uint32_t tButtonColor = 0xECD8D8;
constexpr uint32_t tButtonPressedColor = 0xDFC0C5;
constexpr uint32_t tAccentColor = 0x98636F;
constexpr uint32_t tTextColor = 0x48363C;

// 创建带返回键的二级屏，成功后由调用方加载，删除回调负责清理页内资源。
lv_obj_t *createAppScreen(const char *title, lv_event_cb_t on_delete);
lv_obj_t *createTimeRoller(lv_obj_t *parent, bool hours, unsigned value, lv_event_cb_t on_change);
void setLabelText(lv_obj_t *label, const char *text);
lv_obj_t *createScrollList(lv_obj_t *parent);
lv_obj_t *createCard(lv_obj_t *parent, int y, int height);
void styleSurface(lv_obj_t *object, uint32_t color, int32_t radius);
// 只借用常驻字符串，动态内容另用 lv_label_set_text 复制。
lv_obj_t *createLabel(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);
// 单触摸设备共用拖动取消和点击反馈。回调可在执行中删除按钮。
bool bindButtonClick(lv_obj_t *button, lv_event_cb_t on_click, void *context = nullptr);
lv_obj_t *createAction(lv_obj_t *parent, const char *text, int32_t width, int32_t height,
                       lv_event_cb_t on_click);

}
