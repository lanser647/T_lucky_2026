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
  // 1. 复用已就绪的输出，否则初始化扬声器编解码器
  if (ready_) return true;
  codec_ = bsp_audio_codec_speaker_init();
  if (!codec_) return false;

  // 2. 按 16 kHz、16 位双声道格式打开设备
  esp_codec_dev_sample_info_t format{};
  format.sample_rate = 16000;
  format.channel = 2;
  format.bits_per_sample = 16;
  if (esp_codec_dev_open(codec_, &format) != ESP_OK) return false;

  // 3. 标记设备就绪，设置初始音量并静音
  ready_ = true;
  if (setVolume(volume) && setMuted(true)) return true;

  // 4. 设置失败时关闭设备并撤销就绪标记
  esp_codec_dev_close(codec_);
  ready_ = false;
  return false;
}
bool AudioOutput::write(const int16_t *pcm, size_t sample_count) {
  // 1. 检查设备状态、双声道采样点配对和长度上限
  if (!ready_ || !pcm || sample_count == 0 || sample_count % 2 != 0 ||
      sample_count > static_cast<size_t>(INT_MAX) / sizeof(int16_t)) return false;

  // 2. 将采样点数换算为字节数，阻塞写入 PCM
  return esp_codec_dev_write(codec_, const_cast<int16_t *>(pcm),
                             static_cast<int>(sample_count * sizeof(int16_t))) == ESP_OK;
}
bool AudioOutput::setVolume(uint8_t percent) {
  return ready_ && esp_codec_dev_set_out_vol(codec_, std::min<uint8_t>(percent, 100)) == ESP_OK;
}
bool AudioOutput::setMuted(bool muted) {
  // 1. 设置编解码器静音状态
  if (!ready_ || esp_codec_dev_set_out_mute(codec_, muted) != ESP_OK) return false;

  // 2. 同步控制板载功放，静音时拉低使能脚
  return gpio_set_level(BSP_POWER_AMP_IO, muted ? 0 : 1) == ESP_OK;
}
}
