#pragma once

#include "lvgl.h"

namespace t_lucky {

// 首屏成功后，在 LVGL 锁内注册唯一的跨页提醒检查。
void checkReminders();
bool hasReminder();
void dismissReminder();
bool reminder_init(lv_display_t *display, lv_indev_t *touch);

}
