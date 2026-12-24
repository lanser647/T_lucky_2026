// Adapted from Desk Buddy db_mallet_motion.hpp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, naming and state layout.
#pragma once

#include <cstddef>
#include <cstdint>

namespace t_lucky {

class MalletMotion {
public:
  // LVGL 的角度单位是 0.1°，第 0 帧为静止位置。
  static constexpr int32_t tStrikeAngle = -220;
  static constexpr int32_t tFrameStep = 20;
  static constexpr size_t tFrameCount = 1 + (-tStrikeAngle / tFrameStep);
  static constexpr uint32_t tTickMs = 15;

  bool trigger();
  bool step(uint32_t elapsed_ms);
  bool isActive() const { return phase_ != Phase::Idle; }
  int32_t angle() const { return angle_; }
  size_t frameIndex() const;

private:
  enum class Phase : uint8_t { Idle, Strike, Lift, Rebound };

  Phase phase_ = Phase::Idle;
  bool queued_ = false;
  int32_t angle_ = 0;
  int32_t rebound_ms_ = 0;
};

}
