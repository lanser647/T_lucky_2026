#include "apps/pomodoro/pomodoro_app.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:PomodoroApp";

}

void PomodoroApp::open() {
  TL_LOGI("Pomodoro entry clicked");
}

}
