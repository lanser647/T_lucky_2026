#pragma once

#include <cstdint>

namespace t_lucky {

enum class TimerState { Idle, Running, Paused };

class Stopwatch {
public:
  void start(uint64_t now_ms);
  void pause(uint64_t now_ms);
  void reset() { *this = {}; }
  uint64_t elapsedMs(uint64_t now_ms) const;
  TimerState state() const { return state_; }

private:
  uint64_t started_ms_ = 0;
  uint64_t accumulated_ms_ = 0;
  TimerState state_ = TimerState::Idle;
};

}
