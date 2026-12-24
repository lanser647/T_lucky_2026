// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, TX-only playback and failure cleanup.
#pragma once

#include <cstddef>
#include <cstdint>

#include "audio_codec_ctrl_if.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"

namespace t_lucky {

// 由启动任务准备，交接后只有 audio_play 可操作硬件。
class AudioOutput {
public:
  static AudioOutput &instance();
  static constexpr uint32_t tSampleRateHz = 16000;
  static constexpr uint8_t tDefaultVolume = 30;

  // 成功后仍静音，送入静默帧后再开启功放。
  bool init(uint8_t volume = tDefaultVolume);
  void close();
  // sample_count 是左右声道合计的 int16_t 数量，按帧交错。
  bool write(const int16_t *pcm, size_t sample_count);
  bool setVolume(uint8_t percent);
  bool setMuted(bool muted);

private:
  AudioOutput() = default;
  esp_err_t startTransmitter();
  bool openSpeaker();

  i2s_chan_handle_t tx_ = nullptr;
  const audio_codec_data_if_t *data_ = nullptr;
  const audio_codec_ctrl_if_t *control_ = nullptr;
  const audio_codec_if_t *dac_ = nullptr;
  esp_codec_dev_handle_t codec_ = nullptr;
  bool ready_ = false;
};

}
