// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once
#include "db_button_logic.hpp"
#include "driver/gpio.h"
namespace t_lucky {
// One caller samples each key every 20 ms using monotonic milliseconds.
class ButtonInput {
public:
  bool init();
  void waitRelease() { boot_.waitRelease(); key_.waitRelease(); }
  // 调用方按周期传入单调递增的毫秒时间，两个按键分别计时。
  ButtonPress sample(ButtonId id, uint64_t now_ms);
private:
  ButtonLogic boot_, key_;
  bool ready_ = false;
};
}
