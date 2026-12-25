#include "ui/system_controls.hpp"

#include "apps/game_2048/game_2048_app.hpp"
#include "modules/button/button_service.hpp"
#include "modules/display/display.hpp"
#include "modules/display/screen_manager.hpp"
#include "modules/log/log.hpp"
#include "modules/power/power_manager.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/pomodoro_page.hpp"
#include "ui/pages/shore_clock_page.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/pages/timer_page.hpp"
#include "ui/reminder_view.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:Controls";
lv_obj_t *cover = nullptr;
uint32_t light_ms = 0;
bool wake_pending = false;
bool reboot = false;

void releaseTouch() {
  auto *touch = getDisplayHandles().touch;
  if (lv_indev_get_state(touch) == LV_INDEV_STATE_PRESSED) lv_indev_wait_release(touch);
}

void activity() {
  lv_display_trigger_activity(getDisplayHandles().display);
  if (screenState() == ScreenState::Dimmed) changeScreen(ScreenState::Active);
}

bool createCover(uint32_t color, const char *reason) {
  // 1. 取消在途触摸，顶层对象独占下一次按压
  releaseTouch();
  auto *display = getDisplayHandles().display;
  cover = lv_obj_create(lv_display_get_layer_top(display));
  if (!cover) {
    TL_LOGE("Cannot allocate screen cover");
    return false;
  }
  styleSurface(cover, color, 0);
  lv_obj_set_size(cover, 480, 480);
  lv_obj_add_flag(cover, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(cover, LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_remove_flag(cover, LV_OBJ_FLAG_GESTURE_BUBBLE);

  // 2. 暂停底层高频显示，业务仍按单调时钟运行
  ShoreClockPage::pause(reason);
  TimerPage::setVisible(false);
  discardButtons();
  return true;
}

void closeCover(const char *reason) {
  if (screenState() == ScreenState::Flashlight) TL_LOGI("Flashlight off: %s", reason);
  releaseTouch();
  wake_pending = false;
  changeScreen(ScreenState::Active);
  if (cover) {
    lv_obj_delete(cover);
    cover = nullptr;
  }
  resumePage();
}

void onWake(lv_event_t *) {
  lv_indev_wait_release(getDisplayHandles().touch);
  wake_pending = true;
}

void screenOff() {
  if (!createCover(0, "screen_off")) return;
  if (!lv_obj_add_event_cb(cover, onWake, LV_EVENT_PRESSED, nullptr)) {
    closeCover("wake unavailable");
    return;
  }
  changeScreen(ScreenState::ScreenOff);
}

void onCancel(lv_event_t *) { closeCover("cancel"); }

void onConfirm(lv_event_t *) {
  if (!requestPower(reboot, Game2048App::flush)) return;
  lv_obj_clean(cover);
  auto *title = createLabel(cover, reboot ? "正在重启" : "正在关机", &ui_zh_20, tTextColor);
  if (title) lv_obj_center(title);
}

void showMenu(const char *message = nullptr);

void onShutdown(lv_event_t *) {
  reboot = false;
  showMenu("关机后，闹钟将无法提醒");
}

void onReboot(lv_event_t *) {
  reboot = true;
  showMenu("确定重启设备？");
}

void showMenu(const char *message) {
  // 1. 在同一层内替换菜单，关机和重启均需确认
  if (!cover && !createCover(tBackgroundColor, "power_menu")) return;
  lv_obj_clean(cover);
  auto *card = lv_obj_create(cover);
  if (!card) return closeCover("menu unavailable");
  styleSurface(card, tClockCardColor, 32);
  lv_obj_set_size(card, 400, 348);
  lv_obj_center(card);
  auto *title = createLabel(card, message ? message : "电源菜单", &ui_zh_20, tTextColor);
  auto *cancel = createAction(card, "取消", 320, 60, onCancel);
  if (!title || !cancel) return closeCover("menu unavailable");
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -121);
  lv_obj_align(cancel, LV_ALIGN_CENTER, 0, 110);
  lv_obj_set_style_bg_color(cancel, lv_color_hex(tBackgroundColor), 0);

  // 2. 确认页只保留选中的动作，避免误点另一项
  if (message) {
    auto *confirm = createAction(card, reboot ? "确认重启" : "确认关机", 320, 68, onConfirm);
    if (!confirm) return closeCover("menu unavailable");
    lv_obj_center(confirm);
    lv_obj_set_style_bg_color(confirm, lv_color_hex(0xE7B4BE), 0);
  } else {
    auto *off = createAction(card, "关机", 320, 62, onShutdown);
    auto *restart = createAction(card, "重启", 320, 62, onReboot);
    if (!off || !restart) return closeCover("menu unavailable");
    lv_obj_align(off, LV_ALIGN_CENTER, 0, -44);
    lv_obj_align(restart, LV_ALIGN_CENTER, 0, 32);
    lv_obj_set_style_bg_color(off, lv_color_hex(0xE7B4BE), 0);
    TL_LOGI("Power menu opened");
  }
}

void showFailure(const char *reason) {
  lv_obj_clean(cover);
  auto *label = createLabel(cover, reason, &ui_zh_20, tAccentColor);
  auto *back = createAction(cover, "返回", 240, 64, onCancel);
  if (!label || !back) return closeCover("error");
  lv_obj_align(label, LV_ALIGN_CENTER, 0, -36);
  lv_obj_align(back, LV_ALIGN_CENTER, 0, 52);
}

void flashlight() {
  const auto power = batterySnapshot();
  if (!canIlluminate(power)) {
    TL_LOGW("Flashlight unavailable: power status");
    if (createCover(tBackgroundColor, "battery_warning")) showFailure("请检查电量和供电状态");
    return;
  }
  if (!createCover(0xFFFFFF, "flashlight")) return;
  light_ms = lv_tick_get();
  changeScreen(ScreenState::Flashlight);
  TL_LOGI("Flashlight on, limit=300 s");
}

void dispatch(ButtonEvent event) {
  // 1. 每个覆盖状态都消费整个事件
  const bool long_press = event.press == ButtonPress::LONG;
  const auto id = event.id;
  const auto state = screenState();
  TL_LOGI("Button %s %s", id == ButtonId::Power ? "PWR" : id == ButtonId::Boot ? "BOOT" : "KEY",
          long_press ? "long" : "short");
  switch (buttonTarget(powerStage() != PowerStage::Idle, hasReminder(), state == ScreenState::Flashlight,
                       cover && state != ScreenState::ScreenOff, state == ScreenState::ScreenOff)) {
    case ButtonTarget::Blocked: return;
    case ButtonTarget::Reminder: dismissReminder(); return;
    case ButtonTarget::Flashlight:
      if ((id == ButtonId::Boot && long_press) || (id != ButtonId::Boot && !long_press)) closeCover("button");
      return;
    case ButtonTarget::Menu:
      if (id == ButtonId::Key && !long_press) closeCover("back");
      return;
    case ButtonTarget::Wake: closeCover("wake"); return;
    case ButtonTarget::Page: break;
  }

  // 2. 页面级动作复用触摸入口
  activity();
  releaseTouch();
  if (id == ButtonId::Boot) {
    if (long_press) flashlight();
    else openShortcutApp();
  } else if (id == ButtonId::Key) {
    navigateBack(long_press);
  } else if (long_press) {
    showMenu();
  } else if (!PomodoroPage::toggleIfOpen() && !TimerPage::toggleIfOpen()) {
    screenOff();
  }
}

void onControls(lv_timer_t *) {
  // 1. 关机期间禁止新请求。未断电时恢复亮度和服务
  if (powerStage() != PowerStage::Idle) {
    advancePower();
    if (powerStage() == PowerStage::Ready) {
      blankForShutdown(true);
      finishPowerOff();
    } else if (powerStage() == PowerStage::Failed) {
      blankForShutdown(false);
      showFailure(recoverPower());
      discardButtons();
    }
    return;
  }

  // 2. 唤醒触摸只交给遮罩。实体键按队列顺序分发
  if (wake_pending) closeCover("touch");
  ButtonEvent event{};
  while (takeButton(event)) {
    if (!hasReminder()) checkReminders();
    dispatch(event);
  }

  // 3. 普通策略可暂缓，手电筒期限独立于输入、二维码和 USB
  const auto battery = batterySnapshot();
  const auto state = screenState();
  const bool hold = hasReminder() || cover || TimeSyncPage::showingQr();
  auto *display = getDisplayHandles().display;
  const auto settings = StorageNvs::instance().settings();
  const bool external = battery.valid && battery.vbus_in && !battery.limited;
  if ((hold || (settings.keep_awake && external)) && state != ScreenState::ScreenOff) {
    lv_display_trigger_activity(display);
  }
  const auto elapsed = lv_tick_elaps(light_ms);
  const auto next = idleState(state, settings, lv_display_get_inactive_time(display), external,
                              hold, elapsed, canIlluminate(battery));
  if (state == ScreenState::Flashlight && next != state) {
    closeCover(elapsed >= tFlashlightMs ? "300 s" : "power");
  } else if (state != next) {
    if (next == ScreenState::ScreenOff) screenOff();
    else changeScreen(next);
  }
  applyBrightness();
}
}

bool pageVisible() { return !cover && !hasReminder(); }

void resumePage() {
  discardButtons();
  activity();
  if (pageVisible()) {
    ShoreClockPage::resume();
    refreshHome();
    TimerPage::setVisible(true);
  }
}

void prepareReminder() {
  ShoreClockPage::pause("reminder");
  if (cover) closeCover("reminder");
  activity();
  TimerPage::setVisible(false);
}

bool controls_init() {
  discardButtons();
  activity();
  return lv_timer_create(onControls, 20, nullptr) != nullptr;
}
}
