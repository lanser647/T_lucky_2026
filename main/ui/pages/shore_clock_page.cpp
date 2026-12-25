#include "ui/pages/shore_clock_page.hpp"

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "modules/display/display.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "modules/time/time_service.hpp"
#include "shore_timewheel.h"
#include "ui/assets/images/bay_names.h"
#include "ui/page_widgets.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:Shore";
constexpr auto tInternal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr auto tExternal = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr int32_t tEnterTotalMs = 900;
constexpr int32_t tExitTotalMs = 220;

struct ShoreView {
  lv_obj_t *screen;
  shore_ui_t *clock;
  const char *pause_reason;
  bool invalid;
};
ShoreView view{};

struct TransitionView {
  lv_obj_t *curtain;
  lv_obj_t *banner;
  bool entering;
  bool switched;
};
TransitionView trans{};

void logMemory(const char *event) {
  TL_LOGI("[SHORE_PERF] %s internal_free=%zu min=%zu internal_largest=%zu "
          "psram_free=%zu psram_largest=%zu texture_bytes=%u",
          event, heap_caps_get_free_size(tInternal), heap_caps_get_minimum_free_size(tInternal),
          heap_caps_get_largest_free_block(tInternal), heap_caps_get_free_size(tExternal),
          heap_caps_get_largest_free_block(tExternal),
          view.clock ? unsigned(shore_texture_bytes(view.clock)) : 0u);
}

int currentMinute() {
  // 1. 只读系统快照，时间无效只在变化时告警
  const auto now = TimeService::instance().now();
  if (!now.valid && !view.invalid) TL_LOGW("Time unavailable, displaying --:--");
  if (now.valid && view.invalid) TL_LOGI("System time restored");

  // 2. 负数仅作为占位标志，不写回系统时间
  view.invalid = !now.valid;
  return now.valid ? now.hour * 60 + now.minute : -1;
}

void onClockChanged(lv_event_t *event) {
  // 1. 回到现在时立即取时，不等下一秒
  if (lv_event_get_code(event) == LV_EVENT_READY) {
    shore_follow_now(view.clock, currentMinute());
    TL_LOGI("Follow system time");
    return;
  }

  // 2. 首次探索也有通知，但只有外观改变才合并保存
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  const auto config = shore_get(view.clock);
  if (settings.shore_bay == config.bay && settings.shore_theme == config.theme &&
      settings.shore_panorama == config.panorama) {
    TL_LOGI("Explore simulated time");
    return;
  }
  settings.shore_bay = config.bay;
  settings.shore_theme = config.theme;
  settings.shore_panorama = config.panorama;
  storage.update(settings);
  TL_LOGI("Change bay=%u theme=%u panorama=%d", unsigned(config.bay), unsigned(config.theme),
          config.panorama);
  logMemory("change");
}

void onScreenEvent(lv_event_t *event) {
  // 1. 删除时清除借用句柄，正常离页不删除屏幕
  if (lv_event_get_code(event) == LV_EVENT_DELETE) {
    view = {};
    return;
  }
  if (lv_event_get_code(event) != LV_EVENT_SCREEN_UNLOAD_START) return;

  // 2. 放弃滚轮草稿，暂停动画，提交外观配置
  shore_finish_time(view.clock, false);
  ShoreClockPage::pause("exit");
  StorageNvs::instance().save();
  logMemory("exit");
}

bool createScreen(const shore_config_t &config) {
  // 1. 在当前显示器上创建独立方屏，不注册一级手势
  auto *previous = lv_display_get_default();
  lv_display_set_default(getDisplayHandles().display);
  auto *screen = lv_obj_create(nullptr);
  lv_display_set_default(previous);
  if (!screen) return false;
  styleSurface(screen, 0, 0);

  // 2. 所有回调绑定成功后才发布句柄，失败由父屏释放整棵对象树
  auto *clock = shore_create(screen, &config);
  if (!clock || !lv_obj_add_event_cb(shore_object(clock), onClockChanged, LV_EVENT_VALUE_CHANGED, nullptr) ||
      !lv_obj_add_event_cb(shore_object(clock), onClockChanged, LV_EVENT_READY, nullptr) ||
      !lv_obj_add_event_cb(screen, onScreenEvent, LV_EVENT_ALL, nullptr)) {
    lv_obj_delete(screen);
    return false;
  }
  view.screen = screen;
  view.clock = clock;
  return true;
}

bool mountShoreNow() {
  // 1. 首次进入从启动时加载的配置恢复外观
  const int minute = currentMinute();
  const bool first = !view.screen;
  if (first) {
    logMemory("create_before");
    const auto start_us = esp_timer_get_time();
    const auto settings = StorageNvs::instance().settings();
    const shore_config_t config{uint16_t(minute < 0 ? 720 : minute), 1, settings.shore_bay, true,
                                SHORE_RECT, static_cast<shore_theme_t>(settings.shore_theme),
                                settings.shore_panorama, false};
    if (!createScreen(config)) {
      TL_LOGE("Create shore screen, texture or callbacks failed; keeping home");
      logMemory("create_failed");
      return false;
    }
    TL_LOGI("Created create_ms=%lld", (esp_timer_get_time() - start_us) / 1000);
  }

  // 2. 复用上次外观，每次主动进入都回到真实时间
  shore_follow_now(view.clock, minute);
  shore_suspend(view.clock, false);
  view.pause_reason = nullptr;
  lv_screen_load(view.screen);
  const auto config = shore_get(view.clock);
  TL_LOGI("Follow system time bay=%u theme=%u panorama=%d", unsigned(config.bay), unsigned(config.theme),
          config.panorama);
  logMemory(first ? "create_after" : "reenter");
  return true;
}

const lv_image_dsc_t *bayBannerImage(uint8_t bay) {
  if (bay == 1) return &bay_name_wenfeng;
  if (bay == 2) return &bay_name_jingyue;
  return &bay_name_tanying;
}

void onTransDeleted(lv_event_t *) {
  lv_anim_delete(&trans, nullptr);
  trans = {};
}

void onEnterStep(void *, int32_t ms) {
  if (!trans.curtain) return;
  // 1. 0–180 ms 黑幕渐暗盖住普通时钟
  if (ms < 180) {
    lv_obj_set_style_bg_opa(trans.curtain, static_cast<lv_opa_t>((255 * ms) / 180), 0);
    return;
  }

  // 2. 180–620 ms 居中显示像素海湾名，并在黑幕下完成海岸页加载
  if (!trans.switched) {
    trans.switched = true;
    lv_obj_set_style_bg_opa(trans.curtain, LV_OPA_COVER, 0);
    mountShoreNow();
  }
  if (ms < 380) {
    if (trans.banner) {
      lv_obj_set_style_image_opa(trans.banner, static_cast<lv_opa_t>((255 * (ms - 180)) / 200), 0);
    }
    return;
  }
  if (ms < 620) {
    if (trans.banner) lv_obj_set_style_image_opa(trans.banner, LV_OPA_COVER, 0);
    return;
  }

  // 3. 620–900 ms 海湾名先淡出，黑幕随之渐亮露出像素海岸
  if (trans.banner) {
    const int32_t name_opa = ms < 780 ? (255 * (780 - ms)) / 160 : 0;
    lv_obj_set_style_image_opa(trans.banner, static_cast<lv_opa_t>(name_opa), 0);
  }
  const int32_t bg_opa = ms < 660 ? 255 : (255 * (tEnterTotalMs - ms)) / (tEnterTotalMs - 660);
  lv_obj_set_style_bg_opa(trans.curtain, static_cast<lv_opa_t>(bg_opa), 0);
}

void onExitStep(void *, int32_t ms) {
  if (!trans.curtain) return;
  if (ms < 100) {
    lv_obj_set_style_bg_opa(trans.curtain, static_cast<lv_opa_t>((255 * ms) / 100), 0);
    return;
  }
  if (!trans.switched) {
    trans.switched = true;
    showClockPage();
  }
  const int32_t bg_opa = (255 * (tExitTotalMs - ms)) / (tExitTotalMs - 100);
  lv_obj_set_style_bg_opa(trans.curtain, static_cast<lv_opa_t>(bg_opa), 0);
}

void onTransDone(lv_anim_t *) {
  if (trans.curtain) {
    lv_obj_delete(trans.curtain);
  }
}

bool startTransition(bool entering) {
  auto *display = getDisplayHandles().display;
  if (!display || trans.curtain) return false;
  auto *curtain = lv_obj_create(lv_display_get_layer_top(display));
  if (!curtain) return false;
  styleSurface(curtain, 0x000000, 0);
  lv_obj_set_size(curtain, 480, 480);
  lv_obj_set_style_bg_opa(curtain, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(curtain, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(curtain, LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_remove_flag(curtain, LV_OBJ_FLAG_GESTURE_BUBBLE);
  if (!lv_obj_add_event_cb(curtain, onTransDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(curtain);
    return false;
  }
  trans = {curtain, nullptr, entering, false};

  if (entering) {
    auto *banner = trans.banner = lv_image_create(curtain);
    if (!banner) {
      lv_obj_delete(curtain);
      return false;
    }
    lv_image_set_src(banner, bayBannerImage(StorageNvs::instance().settings().shore_bay));
    lv_obj_set_style_image_recolor(banner, lv_color_hex(0xFFF7F5), 0);
    lv_obj_set_style_image_recolor_opa(banner, LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(banner, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(banner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(banner);
  }

  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, &trans);
  lv_anim_set_exec_cb(&anim, entering ? onEnterStep : onExitStep);
  lv_anim_set_completed_cb(&anim, onTransDone);
  lv_anim_set_values(&anim, 0, entering ? tEnterTotalMs : tExitTotalMs);
  lv_anim_set_duration(&anim, entering ? tEnterTotalMs : tExitTotalMs);
  lv_anim_set_path_cb(&anim, lv_anim_path_linear);
  lv_anim_start(&anim);
  return true;
}
}

bool ShoreClockPage::isActive() {
  return view.screen && lv_display_get_screen_active(getDisplayHandles().display) == view.screen;
}

bool ShoreClockPage::isTransitioning() {
  return trans.curtain != nullptr;
}

void ShoreClockPage::open() {
  if (isActive() || isTransitioning()) return;
  if (!startTransition(true)) {
    mountShoreNow();
  }
}

void ShoreClockPage::close() {
  if (!isActive() || isTransitioning()) return;
  if (!startTransition(false)) {
    showClockPage();
  }
}

void ShoreClockPage::pause(const char *reason) {
  // 1. 只冻结当前海岸，不覆盖已有的暂停原因
  if (!isActive() || view.pause_reason) return;

  // 2. 取消旧触摸并停止动画，不改用户的播放状态
  shore_suspend(view.clock, true);
  view.pause_reason = reason;
  TL_LOGI("Pause reason=%s", reason);
}

void ShoreClockPage::resume() {
  // 1. 只恢复当前页，缓存页继续休眠
  if (!isActive() || !view.pause_reason) return;

  // 2. 重置动画时间基准，调用方随后统一刷新主页
  shore_suspend(view.clock, false);
  TL_LOGI("Resume after=%s", view.pause_reason);
  view.pause_reason = nullptr;
}

void ShoreClockPage::syncTime() {
  if (isActive() && !view.pause_reason && shore_following(view.clock)) {
    shore_follow_now(view.clock, currentMinute());
  }
}
}
