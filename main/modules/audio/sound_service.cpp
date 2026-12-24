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
};

}

SoundService &SoundService::instance() {
  static SoundService service;
  return service;
}

bool SoundService::init(bool enabled) {
  // 1. 保留用户偏好，即使硬件不可用也能切换
  if (queue_) {
    return ready_;
  }
  enabled_ = enabled;
  auto &output = AudioOutput::instance();
  if (!output.init()) {
    return false;
  }

  // 2. 先送入静默帧，稳定后一次性解除静音，短音间不反复切功放
  if (!output.write(pcm_, std::size(pcm_)) || !output.setMuted(false)) {
    TL_LOGE("Cannot prime or unmute speaker");
    output.close();
    return false;
  }
  TL_LOGI("ES8311 ready, 16000 Hz 16-bit stereo, volume=%u%%", unsigned(AudioOutput::tDefaultVolume));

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
  ready_ = true;
  TL_LOGI("audio_play started, stack=%u B priority=%u", unsigned(tStackBytes), unsigned(tPriority));
  return true;
}

bool SoundService::play(SoundEffect effect) {
  // 1. 不可用或交互音已关闭时直接返回
  if (!ready_ || (!enabled_ && effect != SoundEffect::Complete)) {
    return false;
  }

  // 2. 空槽直接提交，满时只有消费者可能取走旧请求，没有第二个生产者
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

void SoundService::run() {
  SoundRequest request{};
  while (true) {
    // 1. 空闲时阻塞。过期的交互音直接跳过，完成音始终保留。
    if (xQueueReceive(queue_, &request, portMAX_DELAY) != pdTRUE) {
      continue;
    }
    if (request.effect != SoundEffect::Complete &&
        (!enabled_ || xTaskGetTickCount() - request.submitted > tMaxDelay)) {
      continue;
    }

    // 2. 串行播放，写失败后停止接收，保留队列以免在途生产者访问悬空句柄
    if (!playEffect(request.effect)) {
      ready_ = false;
      TL_LOGE("PCM write failed, stopping audio_play");
      AudioOutput::instance().close();
      return;
    }
  }
}

bool SoundService::playEffect(SoundEffect effect) {
  size_t first_frame = 0;
  while (true) {
    // 1. 按全局帧号生成左右声道
    const size_t frames = renderEffect(effect, first_frame, pcm_, std::size(pcm_) / 2);
    if (!frames) {
      return true;
    }

    // 2. write 接收采样点数，帧数只在此乘以声道数
    if (!AudioOutput::instance().write(pcm_, frames * 2)) {
      return false;
    }
    first_frame += frames;
  }
}

}
