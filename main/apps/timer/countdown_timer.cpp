#include "apps/timer/countdown_timer.hpp"

namespace t_lucky {

bool CountdownTimer::setDuration(uint32_t seconds) {
  if (state() != TimerState::Idle || seconds >= 86400) {
    return false;
  }
  duration_s_ = seconds;
  return true;
}

bool CountdownTimer::start(uint64_t now_ms) {
  if (!duration_s_ || state() == TimerState::Running) {
    return false;
  }
  elapsed_.start(now_ms);
  return true;
}

uint32_t CountdownTimer::remainingMs(uint64_t now_ms) const {
  const auto used = elapsed_.elapsedMs(now_ms);
  return used >= duration_s_ * 1000 ? 0 : duration_s_ * 1000 - used;
}

bool CountdownTimer::tick(uint64_t now_ms) {
  if (state() != TimerState::Running || remainingMs(now_ms)) {
    return false;
  }
  reset();
  return true;
}

bool CountdownTimer::pause(uint64_t now_ms) {
  // 暂停恰好落在终点时先结算，不能暂停在零。
  if (tick(now_ms)) {
    return true;
  }
  elapsed_.pause(now_ms);
  return false;
}

}
