// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "audio_output.hpp"
#include <algorithm>
#include <climits>
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
namespace t_lucky {
AudioOutput &AudioOutput::instance() { static AudioOutput output; return output; }
bool AudioOutput::init(uint8_t volume) {
  if (ready_) return true;
  codec_ = bsp_audio_codec_speaker_init();
  if (!codec_) return false;
  esp_codec_dev_sample_info_t format{};
  format.sample_rate = 16000;
  format.channel = 2;
  format.bits_per_sample = 16;
  if (esp_codec_dev_open(codec_, &format) != ESP_OK) return false;
  ready_ = true;
  if (setVolume(volume) && setMuted(true)) return true;
  esp_codec_dev_close(codec_);
  ready_ = false;
  return false;
}
bool AudioOutput::write(const int16_t *pcm, size_t sample_count) {
  if (!ready_ || !pcm || sample_count == 0 || sample_count % 2 != 0 ||
      sample_count > static_cast<size_t>(INT_MAX) / sizeof(int16_t)) return false;
  return esp_codec_dev_write(codec_, const_cast<int16_t *>(pcm),
                             static_cast<int>(sample_count * sizeof(int16_t))) == ESP_OK;
}
bool AudioOutput::setVolume(uint8_t percent) {
  return ready_ && esp_codec_dev_set_out_vol(codec_, std::min<uint8_t>(percent, 100)) == ESP_OK;
}
bool AudioOutput::setMuted(bool muted) {
  if (!ready_ || esp_codec_dev_set_out_mute(codec_, muted) != ESP_OK) return false;
  return gpio_set_level(BSP_POWER_AMP_IO, muted ? 0 : 1) == ESP_OK;
}
}
