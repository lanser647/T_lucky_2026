#include "apps/timer/timer_app.hpp"

#include "esp_timer.h"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "ui/pages/timer_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Timer";
Stopwatch watch;
CountdownTimer countdown;
bool pending = false;

uint64_t nowMs() {
  return esp_timer_get_time() / 1000;
}

void complete() {
  pending = true;
  TL_LOGI("Countdown expired");
  TimerApp::refresh();
}

}

void TimerApp::open() {
  // 1. 初次使用时恢复有效时长
  static bool loaded = false;
  if (!loaded) {
    countdown.setDuration(StorageNvs::instance().settings().countdown_s);
    loaded = true;
  }

  // 2. 进入页面时立即按单调时间补画
  auto *screen = TimerPage::create(countdown.durationSeconds());
  if (!screen) {
    TL_LOGE("Create timer page failed");
    return;
  }
  refresh();
  lv_screen_load(screen);
  TL_LOGI("Timer opened");
}

void TimerApp::close() {
  StorageNvs::instance().save();
}

void TimerApp::setDuration(uint32_t seconds) {
  // 1. 零值允许留在滚轮上，但不覆盖上次有效设置
  if (!countdown.setDuration(seconds)) {
    return;
  }

  // 2. 连续滚动复用现有合并保存
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  if (seconds && seconds != settings.countdown_s) {
    settings.countdown_s = seconds;
    storage.update(settings);
  }
  refresh();
}

void TimerApp::toggle(bool down) {
  // 1. 各自结算，暂停恰逢到期时也要发布事件
  const auto now = nowMs();
  const auto state = down ? countdown.state() : watch.state();
  if (state == TimerState::Running) {
    if (!down) {
      watch.pause(now);
    } else if (countdown.pause(now)) {
      complete();
      return;
    }
  } else if (!down) {
    watch.start(now);
  } else if (!countdown.start(now)) {
    return;
  }

  // 2. 刷新当前模式
  TL_LOGI("%s %s", down ? "Countdown" : "Stopwatch",
          state == TimerState::Running ? "paused" : state == TimerState::Paused ? "resumed" : "started");
  refresh();
}

void TimerApp::reset(bool down) {
  // 1. 复位前检查尚未消费的终点
  if (down) {
    if (countdown.tick(nowMs())) {
      complete();
      return;
    }
    countdown.reset();
  } else if (watch.state() == TimerState::Paused) {
    watch.reset();
  } else {
    return;
  }

  // 2. 保留滚轮时长
  TL_LOGI("%s reset", down ? "Countdown" : "Stopwatch");
  refresh();
}

void TimerApp::refresh() {
  TimerPage::refresh(watch, countdown, nowMs());
}

bool TimerApp::takeCompletion() {
  if (countdown.state() == TimerState::Running && countdown.tick(nowMs())) {
    complete();
  }
  const bool expired = pending;
  pending = false;
  return expired;
}

}
