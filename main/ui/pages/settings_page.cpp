#include "ui/pages/settings_page.hpp"

#include "modules/log/log.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Settings";

void onBackClicked(lv_event_t *event) {
  auto *screen = lv_obj_get_screen(lv_event_get_current_target_obj(event));
  showFeaturePage();
  lv_obj_delete(screen);
}

//打开扫码校时页面
void onSyncClicked(lv_event_t *event) {
  auto *screen = lv_obj_get_screen(lv_event_get_current_target_obj(event));
  if (!TimeSyncPage::open(screen)) {
    TL_LOGE("Cannot create sync page");
  }
}

bool createSyncCard(lv_obj_t *screen) {
  // 1. 创建说明卡片
  auto *card = lv_obj_create(screen);
  if (!card) {
    return false;
  }
  styleSurface(card, tClockCardColor, 30);
  lv_obj_set_size(card, 384, 220);
  lv_obj_center(card);

  // 2. 只显示本轮已接入的设置项
  auto *title = createLabel(card, "用手机校准时间", &ui_zh_20, tTextColor);
  auto *hint = createLabel(card, "北京时间 · 无需联网", &ui_zh_20, tAccentColor);
  auto *sync = createAction(card, "扫码校时", 288, 64, onSyncClicked);
  if (!title || !hint || !sync) {
    return false;
  }
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -62);
  lv_obj_align(hint, LV_ALIGN_CENTER, 0, -26);
  lv_obj_align(sync, LV_ALIGN_CENTER, 0, 44);
  return true;
}

}

lv_obj_t *SettingsPage::create() {
  // 1. 独立设置屏不注册一级页面的滑动回调
  auto *screen = lv_obj_create(nullptr);
  if (!screen) {
    return nullptr;
  }
  styleSurface(screen, tBackgroundColor, 0);

  // 2. 创建标题栏和校时入口，失败时连同子对象一起删除
  auto *back = createAction(screen, "返回", 90, 48, onBackClicked);
  auto *title = createLabel(screen, "设置", &ui_zh_20, tTextColor);
  if (!back || !title || !createSyncCard(screen)) {
    lv_obj_delete(screen);
    return nullptr;
  }
  lv_obj_set_pos(back, 24, 24);
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -192);
  return screen;
}

}
