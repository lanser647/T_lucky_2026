// Adapted from Desk Buddy db_time_logic.cpp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, monotonic state updates and pause at expiry.
#include "apps/pomodoro/pomodoro_timer.hpp"

namespace t_lucky {

bool PomodoroTimer::setDurationMinutes(int minutes) {
  // 1. 专注中和暂停时都保留原时长
  if (state_ == PomodoroState::Running || state_ == PomodoroState::Paused ||
      minutes < tMinMinutes || minutes > tMaxMinutes || minutes % tStepMinutes != 0) {
    return false;
  }

  // 2. 应用新时长并回到待开始状态，保留累计完成次数
  minutes_ = static_cast<uint8_t>(minutes);
  reset();
  return true;
}

void PomodoroTimer::start(uint64_t now_ms) {
  // 1. 重复开始不重置计时基准，已完成则开启下一轮
  if (state_ == PomodoroState::Running) {
    return;
  }
  if (state_ == PomodoroState::Finished) {
    reset();
  }

  // 2. 继续时只更新基准，跳过暂停期间
  last_ms_ = now_ms;
  state_ = PomodoroState::Running;
}

bool PomodoroTimer::tick(uint64_t now_ms) {
  // 1. 按单调时钟计算实际流逝的毫秒数
  if (state_ != PomodoroState::Running || now_ms <= last_ms_) {
    return false;
  }
  const uint64_t elapsed_ms = now_ms - last_ms_;
  last_ms_ = now_ms;
  if (elapsed_ms < remaining_ms_) {
    remaining_ms_ -= static_cast<uint32_t>(elapsed_ms);
    return false;
  }

  // 2. 只在跨过终点时计数并发布一次完成事件
  remaining_ms_ = 0;
  state_ = PomodoroState::Finished;
  ++completed_;
  return true;
}

bool PomodoroTimer::pause(uint64_t now_ms) {
  // 1. 补齐最后一次周期检查到按下暂停之间的时间
  if (tick(now_ms)) {
    return true;
  }

  // 2. 到期不能再转入暂停
  if (state_ == PomodoroState::Running) {
    state_ = PomodoroState::Paused;
  }
  return false;
}

void PomodoroTimer::reset() {
  remaining_ms_ = durationMs();
  last_ms_ = 0;
  state_ = PomodoroState::Idle;
}

int PomodoroTimer::progressPercent() const {
  return static_cast<int>((durationMs() - remaining_ms_) * 100U / durationMs());
}

}
