// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026. Board settings follow Waveshare BSP 2.0.1.
#include "platform/audio/audio_output.hpp"

#include <algorithm>
#include <climits>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "esp_codec_dev_defaults.h"
#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Audio";
constexpr int tDacMuteRegister = 0x31;
constexpr int tDacMuteMask = 0x60;

}

AudioOutput &AudioOutput::instance() {
  static AudioOutput output;
  return output;
}

esp_err_t AudioOutput::startTransmitter() {
  // 1. 先压低功放使能脚，避免 Codec 打开时自动开功放
  gpio_config_t amp{};
  amp.pin_bit_mask = 1ULL << BSP_POWER_AMP_IO;
  amp.mode = GPIO_MODE_OUTPUT;
  auto result = gpio_set_level(BSP_POWER_AMP_IO, 0);
  if (result == ESP_OK) {
    result = gpio_config(&amp);
  }
  if (result != ESP_OK) {
    return result;
  }

  // 2. BSP 快捷入口遇错会断言，且不公开回收句柄。这里只申请一路 TX。
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(
      CONFIG_BSP_I2S_NUM, I2S_ROLE_MASTER);
  channel.dma_desc_num = 4;
  channel.dma_frame_num = 128;
  channel.auto_clear_after_cb = true;
  result = i2s_new_channel(&channel, &tx_, nullptr);
  if (result != ESP_OK) {
    return result;
  }

  // 3. 按 ES8311 的 Philips 标准时序启动 MCLK 和双声道输出
  i2s_std_config_t format{};
  format.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(tSampleRateHz);
  format.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  format.gpio_cfg.mclk = BSP_I2S_MCLK;
  format.gpio_cfg.bclk = BSP_I2S_SCLK;
  format.gpio_cfg.ws = BSP_I2S_LCLK;
  format.gpio_cfg.dout = BSP_I2S_DOUT;
  format.gpio_cfg.din = I2S_GPIO_UNUSED;
  result = i2s_channel_init_std_mode(tx_, &format);
  if (result == ESP_OK) {
    result = i2s_channel_enable(tx_);
  }
  return result;
}

bool AudioOutput::openSpeaker() {
  // 1. 借用触摸已建立的总线，控制接口内部将 0x30 右移为 7 位地址
  audio_codec_i2c_cfg_t bus{};
  bus.port = BSP_I2C_NUM;
  bus.addr = ES8311_CODEC_DEFAULT_ADDR;
  bus.bus_handle = bsp_i2c_get_handle();
  control_ = audio_codec_new_i2c_ctrl(&bus);
  audio_codec_i2s_cfg_t stream{};
  stream.port = CONFIG_BSP_I2S_NUM;
  stream.tx_handle = tx_;
  data_ = audio_codec_new_i2s_data(&stream);
  if (!control_ || !data_) {
    return false;
  }

  // 2. 沿用 BSP 的板级增益，功放时序交由 setMuted 单独管理
  es8311_codec_cfg_t speaker{};
  speaker.ctrl_if = control_;
  speaker.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
  speaker.pa_pin = -1;
  speaker.use_mclk = true;
  speaker.hw_gain.pa_voltage = 5.0f;
  speaker.hw_gain.codec_dac_voltage = 3.3f;
  dac_ = es8311_codec_new(&speaker);
  if (!dac_) {
    return false;
  }

  // 3. 打开 Codec，数据接口从此负责 TX 的启停
  esp_codec_dev_cfg_t device{};
  device.dev_type = ESP_CODEC_DEV_TYPE_OUT;
  device.codec_if = dac_;
  device.data_if = data_;
  codec_ = esp_codec_dev_new(&device);
  if (!codec_) {
    return false;
  }
  esp_codec_dev_sample_info_t format{};
  format.sample_rate = tSampleRateHz;
  format.channel = 2;
  format.bits_per_sample = 16;
  const auto result = esp_codec_dev_open(codec_, &format);
  if (result != ESP_CODEC_DEV_OK) {
    TL_LOGE("Open ES8311 failed, codec result=%d", result);
    return false;
  }
  // 4. Codec 内部会重新配置 TX，确认通道确实已经运行
  i2s_chan_info_t info{};
  if (i2s_channel_get_info(tx_, &info) != ESP_OK || !info.is_enabled) {
    TL_LOGE("I2S TX not running after codec open");
    return false;
  }
  TL_LOGI("I2S TX running, DMA=%u B", unsigned(info.total_dma_buf_size));
  return true;
}

bool AudioOutput::init(uint8_t volume) {
  // 1. 拦截重复打开，启动播放通道
  if (ready_) {
    return true;
  }
  if (tx_) {
    return false;
  }
  const auto result = startTransmitter();
  if (result != ESP_OK) {
    TL_LOGE("Start I2S TX failed: %s", esp_err_to_name(result));
    close();
    return false;
  }

  // 2. 打开扬声器并保持静音，任一步失败都回收本次申请的资源
  ready_ = openSpeaker();
  if (!ready_ || !setMuted(true) || !setVolume(volume)) {
    TL_LOGE("ES8311 setup failed");
    close();
    return false;
  }
  return true;
}

void AudioOutput::close() {
  // 1. 关闭功放和设备，设备删除时会关闭已打开的通道
  ready_ = false;
  gpio_set_level(BSP_POWER_AMP_IO, 0);
  if (codec_) {
    esp_codec_dev_delete(codec_);
    codec_ = nullptr;
  }

  // 2. 设备不拥有以下接口，按依赖顺序自行释放，保留共享 I²C
  if (dac_) {
    audio_codec_delete_codec_if(dac_);
    dac_ = nullptr;
  }
  if (data_) {
    audio_codec_delete_data_if(data_);
    data_ = nullptr;
  }
  if (control_) {
    audio_codec_delete_ctrl_if(control_);
    control_ = nullptr;
  }

  // 3. 打开设备中途失败时，按实际通道状态决定是否还需停用 TX
  if (tx_) {
    i2s_chan_info_t info{};
    if (i2s_channel_get_info(tx_, &info) == ESP_OK && info.is_enabled) {
      const auto result = i2s_channel_disable(tx_);
      if (result != ESP_OK) {
        TL_LOGE("Disable I2S TX failed: %s", esp_err_to_name(result));
      }
    }
    const auto result = i2s_del_channel(tx_);
    if (result != ESP_OK) {
      TL_LOGE("Release I2S TX failed: %s", esp_err_to_name(result));
      return;
    }
    tx_ = nullptr;
  }
}

bool AudioOutput::write(const int16_t *pcm, size_t sample_count) {
  // 1. 检查双声道配对和长度上限
  if (!ready_ || !pcm || sample_count == 0 || sample_count % 2 != 0 ||
      sample_count > static_cast<size_t>(INT_MAX) / sizeof(int16_t)) {
    return false;
  }

  // 2. 将采样点数换算为字节数，阻塞写入 PCM
  return esp_codec_dev_write(codec_, const_cast<int16_t *>(pcm),
                             static_cast<int>(sample_count * sizeof(int16_t))) == ESP_CODEC_DEV_OK;
}

bool AudioOutput::setVolume(uint8_t percent) {
  return ready_ && esp_codec_dev_set_out_vol(codec_, std::min<uint8_t>(percent, 100)) == ESP_CODEC_DEV_OK;
}

bool AudioOutput::setMuted(bool muted) {
  // 1. esp_codec_dev 1.5.11 不向上传递 mute 的写入错误，读回 ES8311 DAC 静音位
  if (!ready_ || esp_codec_dev_set_out_mute(codec_, muted) != ESP_CODEC_DEV_OK) {
    return false;
  }
  int value = 0;
  if (esp_codec_dev_read_reg(codec_, tDacMuteRegister, &value) != ESP_CODEC_DEV_OK ||
      (value & tDacMuteMask) != (muted ? tDacMuteMask : 0)) {
    TL_LOGE("ES8311 mute verification failed, muted=%d", muted);
    return false;
  }

  // 2. 确认解除静音后才能开启功放
  return gpio_set_level(BSP_POWER_AMP_IO, muted ? 0 : 1) == ESP_OK;
}

}
