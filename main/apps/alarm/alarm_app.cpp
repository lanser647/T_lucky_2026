#include "apps/alarm/alarm_app.hpp"

#include "modules/alarm/alarm_service.hpp"
#include "modules/log/log.hpp"
#include "modules/time/time_service.hpp"
#include "ui/pages/alarm_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:AlarmApp";

}

void AlarmApp::open() {
  // 1. 创建列表和页面刷新定时器
  auto *screen = AlarmPage::create();
  if (!screen) {
    TL_LOGE("Create alarm page failed");
    return;
  }

  // 2. 从服务快照填充，不重复启动闹钟任务
  refresh();
  lv_screen_load(screen);
  TL_LOGI("Alarm list opened");
}

void AlarmApp::refresh() {
  const auto snapshot = AlarmService::instance().snapshot();
  const auto now = AlarmScheduler::seconds(TimeService::instance().now());
  AlarmPage::refresh(snapshot, now);
}

void AlarmApp::edit(unsigned index) {
  const auto snapshot = AlarmService::instance().snapshot();
  if (index <= snapshot.list.count && index < tMaxAlarms) {
    const bool add = index == snapshot.list.count;
    if (!AlarmPage::edit(index, add ? Alarm{} : snapshot.list.items[index], add)) {
      TL_LOGE("Cannot create alarm editor");
    }
    refresh();
  }
}

void AlarmApp::toggle(unsigned index, bool enabled) {
  if (!AlarmService::instance().enable(index, enabled)) {
    TL_LOGW("Cannot toggle alarm %u", index);
  }
  refresh();
}

bool AlarmApp::save(unsigned index, const Alarm &draft) {
  if (!AlarmService::instance().save(index, draft)) {
    TL_LOGW("Cannot save alarm %u", index);
    return false;
  }
  refresh();
  return true;
}

bool AlarmApp::remove(unsigned index) {
  if (!AlarmService::instance().remove(index)) {
    return false;
  }
  refresh();
  return true;
}

}
