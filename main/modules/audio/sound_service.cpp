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
  if (ringing_ || countdown_ || focus_) {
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

bool SoundService::startAlarm() {
  if (!ready_) {
    return false;
  }
  if (!ringing_.exchange(true)) {
    wakePlayer();
  }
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
  countdown_ = true;
  wakePlayer();
  return true;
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
  TickType_t last_ring = 0;
  bool repeated = false;
  constexpr TickType_t tPeriod = pdMS_TO_TICKS(1500);
  while (true) {
    // 1. 闹钟只保留开关，间隔内阻塞等待停止或超时，不积压声音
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
      const auto elapsed = xTaskGetTickCount() - last_ring;
      if (repeated && elapsed < tPeriod) {
        xQueueReceive(queue_, &request, tPeriod - elapsed);
        continue;
      }
      repeated = true;
      last_ring = xTaskGetTickCount();
      ok = playEffect(SoundEffect::Complete, true);
    } else {
      // 2. 两种到期提示各消费一次。无提醒时再取短音，取到唤醒标记就重查状态
      repeated = false;
      if (countdown_.exchange(false)) {
        ok = playEffect(SoundEffect::Complete, false, true);
      } else if (focus_.exchange(false)) {
        ok = playEffect(SoundEffect::Complete);
      } else {
        if (xQueueReceive(queue_, &request, portMAX_DELAY) != pdTRUE || request.wake_only ||
            !enabled_ || xTaskGetTickCount() - request.submitted > tMaxDelay) {
          continue;
        }
        ok = playEffect(request.effect);
      }
    }

    // 3. 写失败后停止接收，保留队列以免在途生产者访问悬空句柄
    if (!ok) {
      ready_ = false;
      TL_LOGE("Output failed, stopping audio_play");
      AudioOutput::instance().close();
      quiet_ = true;
      return;
    }
  }
}

bool SoundService::playEffect(SoundEffect effect, bool ringing, bool countdown) {
  size_t first_frame = 0;
  while (true) {
    // 1. 每块最多 16 ms。闹钟可抢占所有声音，停止后不再提交下一块。
    if (pause_) return true;
    if (!applyVolume()) return false;
    if (!applied_) return true;
    if (ringing != ringing_ || (!ringing && !countdown && countdown_)) {
      if (!ringing && effect == SoundEffect::Complete) {
        if (countdown) {
          countdown_ = true;
        } else {
          focus_ = true;
        }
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

}
