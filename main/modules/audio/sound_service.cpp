#include "modules/audio/sound_service.hpp"

#include <iterator>

#include "freertos/task.h"
#include "modules/log/log.hpp"
#include "platform/audio/audio_output.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Sound";
constexpr uint32_t tStackBytes = 6144;
constexpr UBaseType_t tPriority = 3;
constexpr TickType_t tMaxDelay = pdMS_TO_TICKS(100);
static_assert(tEffectSampleRateHz == AudioOutput::tSampleRateHz);

struct SoundRequest {
  TickType_t submitted;
  SoundEffect effect;
  bool wake_only = false;
};

}

SoundService &SoundService::instance() {
  static SoundService service;
  return service;
}

bool SoundService::init(bool enabled, uint8_t volume) {
  // 1. 保留用户偏好，即使硬件不可用也能切换
  if (queue_) {
    return ready_;
  }
  enabled_ = enabled;
  auto &output = AudioOutput::instance();
  volume_ = applied_ = volume;
  if (!output.init(volume)) {
    return false;
  }

  // 2. 先送入静默帧，非零音量才解除静音，短音间不反复切功放
  if (!output.write(pcm_, std::size(pcm_)) || (volume && !output.setMuted(false))) {
    TL_LOGE("Cannot prime or unmute speaker");
    output.close();
    return false;
  }
  TL_LOGI("ES8311 ready, 16000 Hz 16-bit stereo, volume=%u%%", unsigned(volume));

  // 3. 单槽队列按值复制，允许用更高优先级的音效覆盖
  queue_ = xQueueCreate(1, sizeof(SoundRequest));
  if (!queue_) {
    TL_LOGE("Create sound queue failed");
    output.close();
    return false;
  }
  TL_LOGI("Sound queue ready, depth=1 item=%zu B", sizeof(SoundRequest));

  // 4. 交接输出所有权，之后仅播放任务碰硬件
  if (xTaskCreate(audioPlayTask, "audio_play", tStackBytes, this, tPriority, nullptr) != pdPASS) {
    TL_LOGE("Create audio_play failed");
    vQueueDelete(queue_);
    queue_ = nullptr;
    output.close();
    return false;
  }
  quiet_ = false;
  ready_ = true;
  TL_LOGI("audio_play started, stack=%u B priority=%u", unsigned(tStackBytes), unsigned(tPriority));
  return true;
}

bool SoundService::play(SoundEffect effect) {
  // 1. 不可用或交互音已关闭时直接返回
  if (!ready_ || (!enabled_ && effect != SoundEffect::Complete)) {
    return false;
  }

  // 2. 专注完成提示单独保留，等待更高优先级的提醒结束
  if (effect == SoundEffect::Complete) {
    focus_ = true;
    wakePlayer();
    return true;
  }
  if (ringing_ || countdown_ || focus_ || preview_) {
    return false;
  }

  // 3. 空槽直接提交，满时只有消费者可能取走旧请求，没有第二个生产者
  const SoundRequest request{xTaskGetTickCount(), effect};
  if (xQueueSend(queue_, &request, 0) == pdTRUE) {
    return true;
  }
  SoundRequest pending{};
  if (xQueuePeek(queue_, &pending, 0) == pdTRUE && pending.effect > effect) {
    return false;
  }
  return xQueueOverwrite(queue_, &request) == pdTRUE;
}

void SoundService::audioPlayTask(void *context) {
  static_cast<SoundService *>(context)->run();
  vTaskDelete(nullptr);
}

void SoundService::wakePlayer() {
  // 队列只负责唤醒。即使此条被覆盖，任务仍能从原子变量读到最新状态。
  const SoundRequest wake{xTaskGetTickCount(), SoundEffect::Click, true};
  xQueueOverwrite(queue_, &wake);
}

bool SoundService::startAlarm(AlarmTone tone) {
  if (!ready_) {
    return false;
  }
  preview_ = false;
  ring_tone_ = static_cast<uint8_t>(tone);
  ++ring_gen_;
  ringing_ = true;
  wakePlayer();
  return true;
}

void SoundService::stopAlarm() {
  if (ringing_.exchange(false)) {
    wakePlayer();
  }
}

bool SoundService::playCountdown() {
  if (!ready_) {
    return false;
  }
  ++countdown_gen_;
  countdown_ = true;
  wakePlayer();
  return true;
}

void SoundService::stopCountdown() {
  if (countdown_.exchange(false)) {
    wakePlayer();
  }
}

bool SoundService::previewTone(AlarmTone tone) {
  if (!ready_ || ringing_) {
    return false;
  }
  preview_tone_ = static_cast<uint8_t>(tone);
  ++preview_gen_;
  preview_ = true;
  wakePlayer();
  return true;
}

void SoundService::stopPreview() {
  if (preview_.exchange(false)) {
    wakePlayer();
  }
}

void SoundService::setVolume(uint8_t volume) {
  if (volume <= 100 && volume_.exchange(volume) != volume && ready_) {
    // 只唤醒阻塞的消费者，不替换已有的音效或停止请求。
    const SoundRequest wake{xTaskGetTickCount(), SoundEffect::Click, true};
    xQueueSend(queue_, &wake, 0);
  }
}

void SoundService::preparePowerOff(bool pause) {
  pause_ = pause;
  if (ready_) wakePlayer();
}

bool SoundService::applyVolume() {
  // 1. 只取最新目标，关机时临时静音，不覆盖用户值
  const uint8_t target = pause_ ? 0 : volume_.load();
  if (target == applied_) return true;

  // 2. 零音量关闭功放并验证静音位，恢复时先设置增益
  auto &output = AudioOutput::instance();
  if (!target) {
    if (!output.setMuted(true)) return false;
  } else if (!output.setVolume(target) || (!applied_ && !output.setMuted(false))) {
    return false;
  }
  applied_ = target;
  return true;
}

void SoundService::run() {
  SoundRequest request{};
  constexpr TickType_t tShortLoopGap = pdMS_TO_TICKS(600);
  while (true) {
    // 1. 优先响应音量与关机静音
    bool ok = applyVolume();
    if (ok && pause_) {
      if (applied_) continue;
      quiet_ = true;
      xQueueReceive(queue_, &request, portMAX_DELAY);
      quiet_ = false;
      continue;
    }
    if (!ok) {
      TL_LOGE("Volume change failed");
    } else if (ringing_) {
      // 2. 正式闹钟优先级最高，零音量时阻塞等待避免空转
      if (!applied_) {
        xQueueReceive(queue_, &request, portMAX_DELAY);
        continue;
      }
      const auto gen = ring_gen_.load();
      const auto tone = static_cast<AlarmTone>(ring_tone_.load());
      bool completed = false;
      ok = playPcm(tone, PcmRole::Alarm, gen, completed);
      if (ok && completed && ringing_ && ring_gen_.load() == gen &&
          ringtoneFrames(tone) < tEffectSampleRateHz * 3 / 2) {
        xQueueReceive(queue_, &request, tShortLoopGap);
      }
    } else if (countdown_) {
      // 3. 倒计时到期播一遍轻柔版 PCM，提前关闭时立刻中断
      const auto gen = countdown_gen_.load();
      bool completed = false;
      ok = playPcm(AlarmTone::Gentle, PcmRole::Countdown, gen, completed);
      if (ok && completed && countdown_gen_.load() == gen) {
        countdown_ = false;
      }
    } else if (focus_.exchange(false)) {
      // 4. 番茄钟完成沿用原有合成音
      ok = playEffect(SoundEffect::Complete);
    } else if (preview_) {
      // 5. 编辑页试听单次播放，被闹钟抢占或播完后自动结束
      const auto gen = preview_gen_.load();
      const auto tone = static_cast<AlarmTone>(preview_tone_.load());
      bool completed = false;
      ok = playPcm(tone, PcmRole::Preview, gen, completed);
      if (ok && (completed || ringing_) && preview_gen_.load() == gen) {
        preview_ = false;
      }
    } else {
      // 6. 无提醒与试听时消费短交互音
      if (xQueueReceive(queue_, &request, portMAX_DELAY) != pdTRUE || request.wake_only ||
          !enabled_ || xTaskGetTickCount() - request.submitted > tMaxDelay) {
        continue;
      }
      ok = playEffect(request.effect);
    }

    // 7. 写失败后停止接收，保留队列以免在途生产者访问悬空句柄
    if (!ok) {
      ready_ = false;
      TL_LOGE("Output failed, stopping audio_play");
      AudioOutput::instance().close();
      quiet_ = true;
      return;
    }
  }
}

bool SoundService::playEffect(SoundEffect effect) {
  size_t first_frame = 0;
  while (true) {
    // 1. 每块最多 16 ms。闹钟、倒计时或试听可抢占短音，完成音被抢占后保留重试
    if (pause_) return true;
    if (!applyVolume()) return false;
    if (!applied_) return true;
    if (ringing_ || countdown_ || (effect != SoundEffect::Complete && preview_)) {
      if (effect == SoundEffect::Complete) {
        focus_ = true;
      }
      return true;
    }

    // 2. 按全局帧号生成左右声道
    const size_t frames = renderEffect(effect, first_frame, pcm_, std::size(pcm_) / 2);
    if (!frames) {
      return true;
    }

    // 3. write 接收采样点数，帧数只在此乘以声道数
    if (!AudioOutput::instance().write(pcm_, frames * 2)) {
      return false;
    }
    first_frame += frames;
  }
}

bool SoundService::playPcm(AlarmTone tone, PcmRole role, uint32_t gen, bool &completed) {
  completed = false;
  size_t first_frame = 0;
  while (true) {
    // 1. 每个 16 ms 分块边界检查关机、音量、停止和抢占条件
    if (pause_) return true;
    if (!applyVolume()) return false;
    if (!applied_) {
      completed = role != PcmRole::Alarm;
      return true;
    }
    if (role == PcmRole::Alarm) {
      if (!ringing_ || ring_gen_.load() != gen) return true;
    } else if (role == PcmRole::Countdown) {
      if (ringing_ || !countdown_ || countdown_gen_.load() != gen) return true;
    } else {
      if (ringing_ || countdown_ || focus_ || !preview_ || preview_gen_.load() != gen) return true;
    }

    // 2. 直接从 Flash 分块读 256 帧并扩为双声道输出
    const size_t frames = readRingtoneChunk(tone, first_frame, pcm_, std::size(pcm_) / 2);
    if (!frames) {
      completed = true;
      return true;
    }
    if (!AudioOutput::instance().write(pcm_, frames * 2)) {
      return false;
    }
    first_frame += frames;
  }
}

}
