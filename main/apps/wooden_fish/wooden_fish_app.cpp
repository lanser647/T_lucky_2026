#include "apps/wooden_fish/wooden_fish_app.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:WoodenFishApp";

}

void WoodenFishApp::open() {
  TL_LOGI("Wooden fish entry clicked");
}

}
