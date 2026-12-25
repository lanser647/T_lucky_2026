#pragma once

#include <atomic>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "modules/audio/sound_effects.hpp"

namespace t_lucky {

class SoundService {
public:
  static SoundService &instance();
  // 仅从启动任务初始化。启动完成后 LVGL 是唯一的请求生产者。
  bool init(bool enabled, uint8_t volume = 30);
  bool isReady() const { return ready_; }
  void setVolume(uint8_t volume);
  void preparePowerOff(bool pause);
  bool isQuiet() const { return quiet_; }
  bool play(SoundEffect effect);
  bool startAlarm(AlarmTone tone = AlarmTone::Energetic);
  void stopAlarm();
  bool playCountdown();
  void stopCountdown();
  bool previewTone(AlarmTone tone);
  void stopPreview();
  // 只控制交互提示，已开始的短音播放完毕，Complete 不受影响。
  void setEnabled(bool enabled) { enabled_ = enabled; }
  bool isEnabled() const { return enabled_; }

private:
  enum class PcmRole : uint8_t { Alarm, Countdown, Preview };
  SoundService() = default;
  static void audioPlayTask(void *context);
  void run();
  void wakePlayer();
  bool playEffect(SoundEffect effect);
  bool playPcm(AlarmTone tone, PcmRole role, uint32_t gen, bool &completed);

  QueueHandle_t queue_ = nullptr;
  std::atomic<bool> enabled_{true};
  std::atomic<bool> ready_{false};
  std::atomic<bool> ringing_{false};
  std::atomic<uint8_t> ring_tone_{static_cast<uint8_t>(AlarmTone::Energetic)};
  std::atomic<uint32_t> ring_gen_{0};
  std::atomic<bool> countdown_{false};
  std::atomic<uint32_t> countdown_gen_{0};
  std::atomic<bool> preview_{false};
  std::atomic<uint8_t> preview_tone_{static_cast<uint8_t>(AlarmTone::Energetic)};
  std::atomic<uint32_t> preview_gen_{0};
  std::atomic<bool> focus_{false};
  std::atomic<uint8_t> volume_{30};
  std::atomic<bool> pause_{false};
  std::atomic<bool> quiet_{true};
  uint8_t applied_ = 30;  // 交接后仅 audio_play 使用
  bool applyVolume();
  int16_t pcm_[256 * 2]{};
};

}
