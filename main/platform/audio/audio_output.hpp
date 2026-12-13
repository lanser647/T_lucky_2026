// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once
#include <cstddef>
#include <cstdint>
#include "esp_codec_dev.h"
namespace t_lucky {
// Single owner. Blocking PCM writes: 16 kHz, signed 16-bit, interleaved stereo.
class AudioOutput {
public:
  static AudioOutput &instance();
  // 首次初始化成功后保持静音，播放前需解除静音。
  bool init(uint8_t volume = 50);
  // sample_count 为左右声道合计的采样点数，须为偶数。
  bool write(const int16_t *pcm, size_t sample_count);
  bool setVolume(uint8_t percent);
  bool setMuted(bool muted);
private:
  AudioOutput() = default;
  esp_codec_dev_handle_t codec_ = nullptr;
  bool ready_ = false;
};
}
