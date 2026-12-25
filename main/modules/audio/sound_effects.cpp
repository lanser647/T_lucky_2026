// Derived from Desk Buddy main/services/sound_service.cpp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, chunk rendering and short release ramps.
#include "modules/audio/sound_effects.hpp"

#include <algorithm>
#include <cmath>

namespace t_lucky {
namespace {

constexpr float tTwoPi = 6.28318530718f;
constexpr size_t tFramesPerMs = tEffectSampleRateHz / 1000;
constexpr size_t tChangeFrame = 120 * tFramesPerMs;
constexpr size_t tReleaseFrames = 2 * tFramesPerMs;
extern const uint8_t tEnergeticStart[] asm("_binary_alarm_energetic_pcm_start");
extern const uint8_t tEnergeticEnd[] asm("_binary_alarm_energetic_pcm_end");
extern const uint8_t tGentleStart[] asm("_binary_alarm_gentle_pcm_start");
extern const uint8_t tGentleEnd[] asm("_binary_alarm_gentle_pcm_end");

void ringtoneRange(AlarmTone tone, const uint8_t *&start, size_t &frames) {
  const uint8_t *end = nullptr;
  if (tone == AlarmTone::Gentle) {
    start = tGentleStart;
    end = tGentleEnd;
  } else {
    start = tEnergeticStart;
    end = tEnergeticEnd;
  }
  frames = end > start ? static_cast<size_t>(end - start) / sizeof(int16_t) : 0;
}

size_t effectFrames(SoundEffect effect) {
  switch (effect) {
    case SoundEffect::Click: return 18 * tFramesPerMs;
    case SoundEffect::WoodFish: return 95 * tFramesPerMs;
    case SoundEffect::Complete: return 260 * tFramesPerMs;
  }
  return 0;
}

float sampleAt(SoundEffect effect, float t) {
  switch (effect) {
    case SoundEffect::Click:
      return std::exp(-t * 160.0f) * std::sin(tTwoPi * 1200.0f * t) * 0.45f;
    case SoundEffect::WoodFish: {
      const float attack = std::min(t / 0.002f, 1.0f);
      const float f1 = 440.0f + 90.0f * std::exp(-t * 80.0f);
      return attack * (0.72f * std::exp(-t * 36.0f) * std::sin(tTwoPi * f1 * t) +
                       0.28f * std::exp(-t * 68.0f) * std::sin(tTwoPi * 860.0f * t));
    }
    case SoundEffect::Complete: {
      if (t < 0.12f) {
        return 0.65f * std::exp(-t * 14.0f) * std::sin(tTwoPi * 523.25f * t);
      }
      const float dt = t - 0.12f;
      return 0.70f * std::exp(-dt * 14.0f) * std::sin(tTwoPi * 783.99f * dt);
    }
  }
  return 0;
}

}

size_t renderEffect(SoundEffect effect, size_t first_frame, int16_t *pcm, size_t capacity_frames) {
  // 1. 限定本块的有效帧数，末块可以不满
  const size_t total = effectFrames(effect);
  if (!pcm || first_frame >= total) {
    return 0;
  }
  const size_t frames = std::min(capacity_frames, total - first_frame);

  // 2. 仅在换音及结尾前 2 ms 渐弱。分块处沿用同一相位和包络。
  for (size_t i = 0; i < frames; ++i) {
    const size_t frame = first_frame + i;
    const size_t end = effect == SoundEffect::Complete && frame < tChangeFrame ? tChangeFrame : total;
    float value = sampleAt(effect, static_cast<float>(frame) / tEffectSampleRateHz);
    if (end - frame <= tReleaseFrames) {
      value *= static_cast<float>(end - frame - 1) / tReleaseFrames;
    }
    const auto sample = static_cast<int16_t>(std::clamp(value, -1.0f, 1.0f) * 22000.0f);
    pcm[2 * i] = sample;
    pcm[2 * i + 1] = sample;
  }
  return frames;
}

size_t ringtoneFrames(AlarmTone tone) {
  const uint8_t *start = nullptr;
  size_t total = 0;
  ringtoneRange(tone, start, total);
  return total;
}

size_t readRingtoneChunk(AlarmTone tone, size_t first_frame, int16_t *pcm, size_t capacity_frames) {
  // 1. 直接按偏移读取 Flash 常量区，末块不足 256 帧时按实际帧数返回
  const uint8_t *start = nullptr;
  size_t total = 0;
  ringtoneRange(tone, start, total);
  if (!pcm || first_frame >= total) {
    return 0;
  }
  const size_t frames = std::min(capacity_frames, total - first_frame);

  // 2. 按小端字节拼装 16-bit 采样并扩为交错双声道，避免对齐风险和整段 RAM 拷贝
  const uint8_t *cursor = start + first_frame * sizeof(int16_t);
  for (size_t i = 0; i < frames; ++i) {
    const auto raw = static_cast<uint16_t>(cursor[2 * i]) |
                     (static_cast<uint16_t>(cursor[2 * i + 1]) << 8);
    const auto sample = static_cast<int16_t>(raw);
    pcm[2 * i] = sample;
    pcm[2 * i + 1] = sample;
  }
  return frames;
}

}
