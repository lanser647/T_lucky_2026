// Adapted from Desk Buddy db_time_logic.hpp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, fixed focus range and explicit finish events.
#pragma once

#include <cstdint>

namespace t_lucky {

enum class PomodoroState : uint8_t { Idle, Running, Paused, Finished };

class PomodoroTimer {
public:
  static constexpr int tStepMinutes = 5;
  static constexpr int tMinMinutes = 5;
  static constexpr int tMaxMinutes = 60;

  bool setDurationMinutes(int minutes);
  void start(uint64_t now_ms);
  // tick 和 pause 仅在本次操作刚好到期时返回 true，读取值对应最近一次推进。
  bool tick(uint64_t now_ms);
  bool pause(uint64_t now_ms);
  void reset();

  PomodoroState state() const { return state_; }
  uint8_t durationMinutes() const { return minutes_; }
  uint32_t remainingSeconds() const { return (remaining_ms_ + 999) / 1000; }
  uint32_t completedCount() const { return completed_; }
  int progressPercent() const;

private:
  uint32_t durationMs() const { return minutes_ * 60000U; }

  PomodoroState state_ = PomodoroState::Idle;
  uint8_t minutes_ = 25;
  uint32_t remaining_ms_ = durationMs();
  uint64_t last_ms_ = 0;
  uint32_t completed_ = 0;
};

}
