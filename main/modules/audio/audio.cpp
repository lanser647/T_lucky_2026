#include "modules/audio/audio.hpp"

#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Audio";

}

void audio_init() {
  const auto settings = StorageNvs::instance().settings();
  if (!SoundService::instance().init(settings.sound_enabled, settings.volume)) {
    TL_LOGW("Audio unavailable, continuing silently");
  }
}

}
