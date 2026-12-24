#pragma once

#include "apps/timer/stopwatch.hpp"

namespace t_lucky {

class CountdownTimer {
public:
  bool setDuration(uint32_t seconds);
  bool start(uint64_t now_ms);
  // 到期只返回一次 true，自动回到设置状态。
  bool tick(uint64_t now_ms);
  bool pause(uint64_t now_ms);
  void reset() { elapsed_.reset(); }
  TimerState state() const { return elapsed_.state(); }
  uint32_t durationSeconds() const { return duration_s_; }
  uint32_t remainingMs(uint64_t now_ms) const;

private:
  Stopwatch elapsed_;
  uint32_t duration_s_ = 300;
};

}
