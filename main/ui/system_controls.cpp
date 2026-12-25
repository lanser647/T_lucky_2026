#include "ui/system_controls.hpp"

#include <algorithm>
#include <cmath>

#include "apps/game_2048/game_2048_app.hpp"
#include "esp_heap_caps.h"
#include "modules/button/button_service.hpp"
#include "modules/display/display.hpp"
#include "modules/display/screen_manager.hpp"
#include "modules/log/log.hpp"
#include "modules/power/power_manager.hpp"
#include "platform/display/display_service.hpp"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/pages/boot_page.hpp"
#include "ui/pages/pomodoro_page.hpp"
#include "ui/pages/shore_clock_page.hpp"
#include "ui/pages/time_sync_page.hpp"
#include "ui/pages/timer_page.hpp"
#include "ui/reminder_view.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:Controls";
constexpr uint32_t tRotateDebounceMs = 700;
constexpr int32_t tRotateSnapMs = 280;
constexpr int32_t tRotateFadeMs = 180;

struct RotateAnim {
  lv_obj_t *curtain;
  lv_obj_t *snapshot;
  lv_draw_buf_t buf;
  uint8_t *pixels;
  uint8_t target;
  int32_t angle;
  bool switched;
  bool has_snapshot;
};

lv_obj_t *cover = nullptr;
uint32_t light_ms = 0;
bool wake_pending = false;
bool reboot = false;
RotateAnim rotate_anim{};
uint8_t rot_candidate = 0;
uint32_t rot_candidate_ms = 0;

void releaseRotateSnapshot() {
  if (rotate_anim.snapshot) {
    lv_image_set_src(rotate_anim.snapshot, nullptr);
  }
  if (rotate_anim.buf.data) {
    lv_image_cache_drop(&rotate_anim.buf);
    rotate_anim.buf = {};
  }
  if (rotate_anim.pixels) {
    heap_caps_free(rotate_anim.pixels);
    rotate_anim.pixels = nullptr;
  }
}

void onRotateDeleted(lv_event_t *) {
  lv_anim_delete(&rotate_anim, nullptr);
  releaseRotateSnapshot();
  rotate_anim = {};
}

void onRotateStep(void *, int32_t ms) {
  if (!rotate_anim.curtain) return;
  const int32_t mid = rotate_anim.has_snapshot ? 130 : 80;
  const int32_t total = rotate_anim.has_snapshot ? tRotateSnapMs : tRotateFadeMs;

  if (ms < mid) {
    const int32_t p = (255 * ms) / mid;
    lv_obj_set_style_bg_opa(rotate_anim.curtain, static_cast<lv_opa_t>(p), 0);
    if (rotate_anim.snapshot) {
      lv_image_set_rotation(rotate_anim.snapshot, (rotate_anim.angle * p) / 255);
      lv_image_set_scale(rotate_anim.snapshot, 256 - (38 * p) / 255);
      lv_obj_set_style_image_opa(rotate_anim.snapshot, static_cast<lv_opa_t>(255 - p), 0);
    }
    return;
  }

  if (!rotate_anim.switched) {
    rotate_anim.switched = true;
    lv_obj_set_style_bg_opa(rotate_anim.curtain, LV_OPA_COVER, 0);
    if (rotate_anim.snapshot) {
      lv_obj_add_flag(rotate_anim.snapshot, LV_OBJ_FLAG_HIDDEN);
      releaseRotateSnapshot();
    }
    if (setDisplayRotation(rotate_anim.target)) {
      auto &storage = StorageNvs::instance();
      auto settings = storage.settings();
      settings.screen_rotation = rotate_anim.target;
      storage.update(settings);
      lv_refr_now(getDisplayHandles().display);
    }
  }

  const int32_t opa = (255 * (total - ms)) / (total - mid);
  lv_obj_set_style_bg_opa(rotate_anim.curtain, static_cast<lv_opa_t>(std::clamp<int32_t>(opa, 0, 255)), 0);
}

void onRotateDone(lv_anim_t *) {
  if (rotate_anim.curtain) {
    lv_obj_delete(rotate_anim.curtain);
  }
}

void startRotateTransition(uint8_t target) {
  auto *display = getDisplayHandles().display;
  if (!display || rotate_anim.curtain) return;
  const uint8_t current = displayRotation();
  if (current == target) return;

  // 1. 创建纯黑过渡层拦截触摸，避免旋转瞬间误触
  auto *curtain = lv_obj_create(lv_display_get_layer_top(display));
  if (!curtain) {
    setDisplayRotation(target);
    return;
  }
  styleSurface(curtain, 0x000000, 0);
  lv_obj_set_size(curtain, 480, 480);
  lv_obj_set_style_bg_opa(curtain, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(curtain, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(curtain, LV_OBJ_FLAG_PRESS_LOCK);
  if (!lv_obj_add_event_cb(curtain, onRotateDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(curtain);
    setDisplayRotation(target);
    return;
  }

  const uint8_t delta = (target + 4 - current) & 3;
  rotate_anim = {};
  rotate_anim.curtain = curtain;
  rotate_anim.target = target;
  rotate_anim.angle = delta == 3 ? -300 : 300;

  // 2. 尝试在 PSRAM 生成当前屏快照实现微旋淡切，内存紧张时自动降级纯淡切
  constexpr auto tFmt = LV_COLOR_FORMAT_RGB565;
  const auto stride = lv_draw_buf_width_to_stride(480, tFmt);
  const size_t bytes = stride * 480;
  auto *pixels = static_cast<uint8_t *>(heap_caps_aligned_alloc(
      LV_DRAW_BUF_ALIGN, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  auto *active = lv_display_get_screen_active(display);
  if (pixels && active &&
      lv_draw_buf_init(&rotate_anim.buf, 480, 480, tFmt, stride, pixels, bytes) == LV_RESULT_OK &&
      lv_snapshot_take_to_draw_buf(active, tFmt, &rotate_anim.buf) == LV_RESULT_OK) {
    rotate_anim.pixels = pixels;
    rotate_anim.snapshot = lv_image_create(curtain);
    if (rotate_anim.snapshot) {
      lv_image_set_src(rotate_anim.snapshot, &rotate_anim.buf);
      lv_image_set_pivot(rotate_anim.snapshot, 240, 240);
      lv_obj_center(rotate_anim.snapshot);
      lv_obj_remove_flag(rotate_anim.snapshot, LV_OBJ_FLAG_CLICKABLE);
      rotate_anim.has_snapshot = true;
    } else {
      releaseRotateSnapshot();
    }
  } else if (pixels) {
    heap_caps_free(pixels);
  }

  // 3. 启动微旋淡切或降级淡切动画
  const int32_t total = rotate_anim.has_snapshot ? tRotateSnapMs : tRotateFadeMs;
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, &rotate_anim);
  lv_anim_set_exec_cb(&anim, onRotateStep);
  lv_anim_set_completed_cb(&anim, onRotateDone);
  lv_anim_set_values(&anim, 0, total);
  lv_anim_set_duration(&anim, total);
  lv_anim_set_path_cb(&anim, lv_anim_path_linear);
  lv_anim_start(&anim);
}

uint8_t detectOrientation(const ImuSample &s, uint8_t current) {
  if (std::fabs(s.accel_z) > 7.2f) return current;
  const float abs_x = std::fabs(s.accel_x);
  const float abs_y = std::fabs(s.accel_y);
  if (std::max(abs_x, abs_y) < 5.5f || std::fabs(abs_x - abs_y) < 1.8f) return current;
  if (abs_y > abs_x) return s.accel_y > 0.0f ? 0 : 2;
  return s.accel_x > 0.0f ? 1 : 3;
}

void updateAutoRotate(const Settings &settings, ScreenState state) {
  const bool allow = !settings.rotation_locked && state == ScreenState::Active && !cover &&
                     !hasReminder() && !BootPage::isActive() && !ShoreClockPage::isTransitioning() &&
                     !rotate_anim.curtain;
  requestImu(allow, ImuClient::AutoRotate);
  if (!allow) {
    rot_candidate = displayRotation();
    rot_candidate_ms = 0;
    return;
  }
  auto *touch = getDisplayHandles().touch;
  if (touch && lv_indev_get_state(touch) == LV_INDEV_STATE_PRESSED) return;

  ImuSample sample{};
  if (!imuSnapshot(sample)) return;
  const uint8_t current = displayRotation();
  const uint8_t detected = detectOrientation(sample, current);
  if (detected == current) {
    rot_candidate = current;
    rot_candidate_ms = 0;
    return;
  }
  const uint32_t now_ms = lv_tick_get();
  if (detected != rot_candidate || !rot_candidate_ms) {
    rot_candidate = detected;
    rot_candidate_ms = now_ms;
    return;
  }
  if (lv_tick_elaps(rot_candidate_ms) >= tRotateDebounceMs) {
    rot_candidate_ms = 0;
    TL_LOGI("Auto-rotate %u -> %u (ax=%.2f ay=%.2f az=%.2f)", unsigned(current), unsigned(detected),
            sample.accel_x, sample.accel_y, sample.accel_z);
    startRotateTransition(detected);
  }
}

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
  auto *title = createLabel(cover, reboot ? "正在重启" : "正在关机", &ui_zh_20, currentTheme().text);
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
  const auto &theme = currentTheme();
  if (!cover && !createCover(theme.bg, "power_menu")) return;
  lv_obj_clean(cover);
  auto *card = lv_obj_create(cover);
  if (!card) return closeCover("menu unavailable");
  styleSurface(card, theme.card, 32);
  lv_obj_set_size(card, 400, 348);
  lv_obj_center(card);
  auto *title = createLabel(card, message ? message : "电源菜单", &ui_zh_20, theme.text);
  auto *cancel = createAction(card, "取消", 320, 60, onCancel);
  if (!title || !cancel) return closeCover("menu unavailable");
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -121);
  lv_obj_align(cancel, LV_ALIGN_CENTER, 0, 110);
  lv_obj_set_style_bg_color(cancel, lv_color_hex(theme.bg), 0);

  // 2. 确认页只保留选中的动作，避免误点另一项
  if (message) {
    auto *confirm = createAction(card, reboot ? "确认重启" : "确认关机", 320, 68, onConfirm);
    if (!confirm) return closeCover("menu unavailable");
    lv_obj_center(confirm);
    lv_obj_set_style_bg_color(confirm, lv_color_hex(theme.danger), 0);
  } else {
    auto *off = createAction(card, "关机", 320, 62, onShutdown);
    auto *restart = createAction(card, "重启", 320, 62, onReboot);
    if (!off || !restart) return closeCover("menu unavailable");
    lv_obj_align(off, LV_ALIGN_CENTER, 0, -44);
    lv_obj_align(restart, LV_ALIGN_CENTER, 0, 32);
    lv_obj_set_style_bg_color(off, lv_color_hex(theme.danger), 0);
    TL_LOGI("Power menu opened");
  }
}

void showFailure(const char *reason) {
  lv_obj_clean(cover);
  auto *label = createLabel(cover, reason, &ui_zh_20, currentTheme().accent_soft);
  auto *back = createAction(cover, "返回", 240, 64, onCancel);
  if (!label || !back) return closeCover("error");
  lv_obj_align(label, LV_ALIGN_CENTER, 0, -36);
  lv_obj_align(back, LV_ALIGN_CENTER, 0, 52);
}

void flashlight() {
  const auto power = batterySnapshot();
  if (!canIlluminate(power)) {
    TL_LOGW("Flashlight unavailable: power status");
    if (createCover(currentTheme().bg, "battery_warning")) showFailure("请检查电量和供电状态");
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

  // 2. 开机动画或过渡期间屏蔽页面级实体键，避免误触快捷键或菜单
  if (BootPage::isActive() || ShoreClockPage::isTransitioning() || rotate_anim.curtain) {
    return;
  }

  // 3. 页面级动作复用触摸入口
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
  const bool hold = hasReminder() || cover || TimeSyncPage::showingQr() ||
                    BootPage::isActive() || ShoreClockPage::isTransitioning() || rotate_anim.curtain;
  auto *display = getDisplayHandles().display;
  const auto settings = StorageNvs::instance().settings();
  updateAutoRotate(settings, state);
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
