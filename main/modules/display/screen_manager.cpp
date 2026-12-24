#include "modules/display/screen_manager.hpp"

#include "modules/display/display.hpp"
#include "modules/log/log.hpp"
#include "platform/display/display_service.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:Screen";
ScreenState state = ScreenState::Active;
uint8_t applied = 255;
uint32_t last_write_ms = 0;
bool failed = false;
bool blanked = false;
}

ScreenState screenState() { return state; }

void applyBrightness(bool force) {
  const auto level = blanked ? 0 : screenBrightness(state, StorageNvs::instance().settings());
  if (!force && (level == applied || lv_tick_elaps(last_write_ms) < (failed ? 1000U : 50U))) return;
  last_write_ms = lv_tick_get();
  failed = !setDisplayBrightness(level);
  applied = failed ? 255 : level;
}

void changeScreen(ScreenState next) {
  if (state == next) return;
  auto *display = getDisplayHandles().display;
  // 1. 仅冻结显示刷新，保留触摸读取、业务和提醒定时器
  if (next == ScreenState::ScreenOff) {
    lv_display_enable_invalidation(display, false);
    TL_LOGI("Screen off");
  } else if (state == ScreenState::ScreenOff) {
    lv_display_enable_invalidation(display, true);
    lv_obj_invalidate(lv_display_get_screen_active(display));
    TL_LOGI("Screen awake");
  } else if (next == ScreenState::Dimmed) {
    TL_LOGI("Screen dimmed");
  }

  // 2. 状态切换立即生效，普通滑动由 50 ms 限频
  state = next;
  applyBrightness(true);
}

void blankForShutdown(bool blank) {
  blanked = blank;
  applyBrightness(true);
}
}
