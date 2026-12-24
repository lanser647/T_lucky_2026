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
  bool init(bool enabled);
  bool play(SoundEffect effect);
  bool startAlarm();
  void stopAlarm();
  bool playCountdown();
  // 只控制交互提示，已开始的短音播放完毕，Complete 不受影响。
  void setEnabled(bool enabled) { enabled_ = enabled; }
  bool isEnabled() const { return enabled_; }

private:
  SoundService() = default;
  static void audioPlayTask(void *context);
  void run();
  void wakePlayer();
  bool playEffect(SoundEffect effect, bool ringing = false, bool countdown = false);

  QueueHandle_t queue_ = nullptr;
  std::atomic<bool> enabled_{true};
  std::atomic<bool> ready_{false};
  std::atomic<bool> ringing_{false};
  std::atomic<bool> countdown_{false};
  std::atomic<bool> focus_{false};
  int16_t pcm_[256 * 2]{};
};

}
