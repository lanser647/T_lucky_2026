//木锤运动控制逻辑
#include "apps/wooden_fish/mallet_motion.hpp"

#include <algorithm>

namespace t_lucky {
namespace {

constexpr int32_t tMinLiftAngle = -100;
constexpr int32_t tMaxStepAngle = 60;
constexpr int32_t tStrikePer10Ms = 37;
constexpr int32_t tLiftPer10Ms = 32;
constexpr int32_t tReboundMs = 160;

int32_t angleDelta(int32_t elapsed_ms, int32_t speed) {
  return std::clamp<int32_t>((elapsed_ms * speed + 5) / 10, 1, tMaxStepAngle);
}

}

bool MalletMotion::trigger() {
  // 1. 静止时立刻推进一帧，不等下一个周期
  if (!isActive()) {
    phase_ = Phase::Strike;
    return step(tTickMs);
  }

  // 2. 连敲最多追加一次动作，回弹途中从当前位置接续
  if (phase_ == Phase::Rebound) {
    phase_ = angle_ <= tMinLiftAngle ? Phase::Lift : Phase::Strike;
  } else {
    queued_ = true;
  }
  return false;
}

bool MalletMotion::step(uint32_t elapsed_ms) {
  // 1. 限制卡顿后的单步位移
  const int32_t dt = static_cast<int32_t>(std::clamp<uint32_t>(elapsed_ms, 1U, 18U));
  const int32_t previous = angle_;

  // 2. 下击到底后，按是否有连敲决定抬起再敲或平滑回弹
  switch (phase_) {
    case Phase::Idle:
      return false;
    case Phase::Strike:
      angle_ = std::max(tStrikeAngle, angle_ - angleDelta(dt, tStrikePer10Ms));
      if (angle_ == tStrikeAngle) {
        phase_ = queued_ ? Phase::Lift : Phase::Rebound;
        queued_ = false;
        rebound_ms_ = 0;
      }
      break;
    case Phase::Lift:
      angle_ = std::min(tMinLiftAngle, angle_ + angleDelta(dt, tLiftPer10Ms));
      if (angle_ == tMinLiftAngle) {
        phase_ = Phase::Strike;
      }
      break;
    case Phase::Rebound: {
      rebound_ms_ += dt;
      const int32_t left = std::max<int32_t>(0, tReboundMs - rebound_ms_);
      const int32_t target = tStrikeAngle * left * left / (tReboundMs * tReboundMs);
      angle_ = std::min(target, angle_ + tMaxStepAngle);
      if (!left) {
        phase_ = Phase::Idle;
      }
      break;
    }
  }
  return angle_ != previous;
}

size_t MalletMotion::frameIndex() const {
  return static_cast<size_t>((-angle_ + tFrameStep / 2) / tFrameStep);
}

}
