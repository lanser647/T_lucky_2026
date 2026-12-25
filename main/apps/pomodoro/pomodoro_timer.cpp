// Adapted from Desk Buddy db_time_logic.cpp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-25 for T_lucky_2026, dual countdown/countup modes and effective focus accounting.
#include "apps/pomodoro/pomodoro_timer.hpp"

namespace t_lucky {

bool PomodoroTimer::setMode(PomodoroMode mode) {
  // 1. 仅空闲状态允许切换模式
  if (state_ != PomodoroState::Idle) {
    return false;
  }
  mode_ = mode;
  reset();
  return true;
}

bool PomodoroTimer::setDurationMinutes(int minutes) {
  // 1. 专注中和暂停时保留原时长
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
  const uint64_t delta_ms = now_ms - last_ms_;
  last_ms_ = now_ms;

  // 2. 正计时无限累加，不自动到期
  if (mode_ == PomodoroMode::Countup) {
    elapsed_ms_ += delta_ms;
    return false;
  }

  // 3. 倒计时扣减剩余时长，仅跨过终点时记完成并截齐有效时长
  if (delta_ms < remaining_ms_) {
    remaining_ms_ -= static_cast<uint32_t>(delta_ms);
    elapsed_ms_ += delta_ms;
    return false;
  }
  elapsed_ms_ += remaining_ms_;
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
  elapsed_ms_ = 0;
  settled_s_ = 0;
  last_ms_ = 0;
  state_ = PomodoroState::Idle;
}

uint32_t PomodoroTimer::takeUnsettledSeconds() {
  const uint32_t total_s = elapsedSeconds();
  if (total_s <= settled_s_) {
    return 0;
  }
  const uint32_t delta = total_s - settled_s_;
  settled_s_ = total_s;
  return delta;
}

int PomodoroTimer::progressPercent() const {
  if (mode_ == PomodoroMode::Countup) {
    return static_cast<int>((elapsed_ms_ % 60000ULL) * 100ULL / 60000ULL);
  }
  return static_cast<int>((durationMs() - remaining_ms_) * 100U / durationMs());
}

int PomodoroTimer::arcValue() const {
  if (mode_ == PomodoroMode::Countup) {
    return static_cast<int>((elapsed_ms_ % 60000ULL) * 1000ULL / 60000ULL);
  }
  return static_cast<int>(remaining_ms_ * 1000ULL / durationMs());
}

}
