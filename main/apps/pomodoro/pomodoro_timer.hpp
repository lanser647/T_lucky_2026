// Adapted from Desk Buddy db_time_logic.hpp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-25 for T_lucky_2026, dual countdown/countup modes and effective focus accounting.
#pragma once

#include <cstdint>

namespace t_lucky {

enum class PomodoroState : uint8_t { Idle, Running, Paused, Finished };
enum class PomodoroMode : uint8_t { Countdown = 0, Countup = 1 };

class PomodoroTimer {
public:
  static constexpr int tStepMinutes = 5;
  static constexpr int tMinMinutes = 5;
  static constexpr int tMaxMinutes = 60;

  bool setMode(PomodoroMode mode);
  bool setDurationMinutes(int minutes);
  void start(uint64_t now_ms);
  // tick 和 pause 仅在倒计时刚好到期时返回 true，正计时不会自动结束。
  bool tick(uint64_t now_ms);
  bool pause(uint64_t now_ms);
  void reset();

  // 取出本段尚未入账的有效运行秒数，避免周期检查点与结束时重复累计。
  uint32_t takeUnsettledSeconds();

  PomodoroMode mode() const { return mode_; }
  PomodoroState state() const { return state_; }
  uint8_t durationMinutes() const { return minutes_; }
  uint32_t remainingSeconds() const { return (remaining_ms_ + 999) / 1000; }
  uint32_t elapsedSeconds() const { return static_cast<uint32_t>(elapsed_ms_ / 1000); }
  uint32_t displaySeconds() const {
    return mode_ == PomodoroMode::Countdown ? remainingSeconds() : elapsedSeconds();
  }
  uint32_t completedCount() const { return completed_; }
  int progressPercent() const;
  // 0..1000：倒计时表示剩余比例，正计时按 60 秒循环。
  int arcValue() const;

private:
  uint32_t durationMs() const { return minutes_ * 60000U; }

  PomodoroMode mode_ = PomodoroMode::Countdown;
  PomodoroState state_ = PomodoroState::Idle;
  uint8_t minutes_ = 25;
  uint32_t remaining_ms_ = durationMs();
  uint64_t elapsed_ms_ = 0;
  uint32_t settled_s_ = 0;
  uint64_t last_ms_ = 0;
  uint32_t completed_ = 0;
};

}
