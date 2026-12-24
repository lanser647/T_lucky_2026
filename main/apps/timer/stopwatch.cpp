#include "apps/timer/stopwatch.hpp"

namespace t_lucky {

void Stopwatch::start(uint64_t now_ms) {
  if (state_ != TimerState::Running) {
    started_ms_ = now_ms;
    state_ = TimerState::Running;
  }
}

void Stopwatch::pause(uint64_t now_ms) {
  if (state_ == TimerState::Running) {
    accumulated_ms_ = elapsedMs(now_ms);
    state_ = TimerState::Paused;
  }
}

uint64_t Stopwatch::elapsedMs(uint64_t now_ms) const {
  // 已结算的时间加本次运行区间，不包含暂停时间。
  return accumulated_ms_ + (state_ == TimerState::Running && now_ms > started_ms_ ? now_ms - started_ms_ : 0);
}

}
