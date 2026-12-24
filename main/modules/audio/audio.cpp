#include "modules/audio/audio.hpp"

#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Audio";

}

void audio_init() {
  if (!SoundService::instance().init(StorageNvs::instance().settings().sound_enabled)) {
    TL_LOGW("Audio unavailable, continuing silently");
  }
}

}
