#pragma once

#include "modules/storage/storage_nvs.hpp"

namespace t_lucky {

enum class ScreenState { Active, Dimmed, ScreenOff, Flashlight };
constexpr uint32_t tFlashlightMs = 300000;

// 空闲时间由 LVGL 提供。主动熄屏和手电筒都不受常亮策略影响。
inline ScreenState idleState(ScreenState state, Settings settings, uint32_t idle_ms,
                             bool usb, bool hold, uint32_t light_ms, bool light_allowed) {
  if (state == ScreenState::ScreenOff) return state;
  if (state == ScreenState::Flashlight) {
    return light_ms >= tFlashlightMs || !light_allowed ? ScreenState::Active : state;
  }
  if (hold || !settings.timeout_s || (usb && settings.keep_awake)) return ScreenState::Active;
  const uint32_t limit = settings.timeout_s * 1000U;
  if (idle_ms >= limit) return ScreenState::ScreenOff;
  return idle_ms >= limit - 10000 ? ScreenState::Dimmed : ScreenState::Active;
}

inline uint8_t screenBrightness(ScreenState state, Settings settings) {
  if (state == ScreenState::ScreenOff) return 0;
  if (state == ScreenState::Flashlight) return 100;
  return state == ScreenState::Dimmed ? 10 : settings.brightness;
}

// 仅 LVGL 上下文调用。短时覆盖不写配置。
ScreenState screenState();
void changeScreen(ScreenState next);
void applyBrightness(bool force = false);
void blankForShutdown(bool blank);

}
