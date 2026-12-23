#include "apps/alarm/alarm_app.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:AlarmApp";

}

void AlarmApp::open() {
  TL_LOGI("Alarm entry clicked");
}

}
