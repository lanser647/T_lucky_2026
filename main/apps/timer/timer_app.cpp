#include "apps/timer/timer_app.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:TimerApp";

}

void TimerApp::open() {
  TL_LOGI("Timer entry clicked");
}

}
