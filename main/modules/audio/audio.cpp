#include "modules/audio/audio.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Audio";

}

void audio_init() {
  // TODO: 初始化音频硬件，创建播放队列和播放任务。
  TL_LOGI("audio_init reserved, not implemented");
}

}
