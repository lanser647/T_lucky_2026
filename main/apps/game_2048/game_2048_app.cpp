#include "apps/game_2048/game_2048_app.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Game2048App";

}

void Game2048App::open() {
  TL_LOGI("2048 entry clicked");
}

}
