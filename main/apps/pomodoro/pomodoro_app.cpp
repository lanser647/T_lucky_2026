#include "apps/pomodoro/pomodoro_app.hpp"

#include "apps/pomodoro/pomodoro_timer.hpp"
#include "esp_timer.h"
#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "ui/pages/pomodoro_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Pomodoro";
constexpr uint32_t tCheckMs = 250;
PomodoroTimer timer;
lv_timer_t *check_timer = nullptr;

uint64_t nowMs() {
  return static_cast<uint64_t>(esp_timer_get_time()) / 1000;
}

void notifyCompletion() {
  // 1. 只消费核心从 Running 进入 Finished 时的事件
  lv_timer_pause(check_timer);
  const bool queued = SoundService::instance().play(SoundEffect::Complete);

  // 2. 记录提交结果，页面不可见时也会到达这里
  TL_LOGI("Finished, count=%lu reminder=%s", static_cast<unsigned long>(timer.completedCount()),
          queued ? "queued" : "unavailable");
}

void onCheckTimer(lv_timer_t *) {
  if (timer.tick(nowMs())) {
    notifyCompletion();
  }
  PomodoroPage::refresh(timer);
}

}

void PomodoroApp::open() {
  // 1. 首次打开加载时长并建立唯一的到期检查，跨页面保留
  if (!check_timer) {
    timer.setDurationMinutes(StorageNvs::instance().settings().focus_minutes);
    check_timer = lv_timer_create(onCheckTimer, tCheckMs, nullptr);
    if (!check_timer) {
      TL_LOGE("Create focus timer failed");
      return;
    }
    lv_timer_pause(check_timer);
  }

  // 2. 创建成功后补齐离页时间，再显示最新状态
  auto *screen = PomodoroPage::create();
  if (!screen) {
    TL_LOGE("Create focus page failed");
    return;
  }
  onCheckTimer(check_timer);
  lv_screen_load(screen);
  TL_LOGI("Pomodoro opened");
}

void PomodoroApp::toggle() {
  // 1. 暂停时也可能恰好到期，不能漏报或直接启动下一轮
  const auto now_ms = nowMs();
  if (timer.state() == PomodoroState::Running) {
    if (timer.pause(now_ms)) {
      notifyCompletion();
    } else {
      lv_timer_pause(check_timer);
      TL_LOGI("Paused");
    }
  } else {
    // 2. 新一轮或继续都从当前单调时间起算
    const bool resume = timer.state() == PomodoroState::Paused;
    timer.start(now_ms);
    lv_timer_reset(check_timer);
    lv_timer_resume(check_timer);
    TL_LOGI("%s, duration=%u min", resume ? "Resumed" : "Started", unsigned(timer.durationMinutes()));
  }

  // 3. 同步按钮状态和倒计时
  PomodoroPage::refresh(timer);
}

void PomodoroApp::reset() {
  // 1. 若周期检查尚未观察到到期，先结算再复位
  if (timer.tick(nowMs())) {
    notifyCompletion();
  }
  lv_timer_pause(check_timer);

  // 2. 保留本次开机以来的完成次数
  timer.reset();
  PomodoroPage::refresh(timer);
  TL_LOGI("Reset");
}

void PomodoroApp::adjust(bool increase) {
  // 1. 由核心统一校验状态和上下限
  const int delta = increase ? PomodoroTimer::tStepMinutes : -PomodoroTimer::tStepMinutes;
  if (!timer.setDurationMinutes(timer.durationMinutes() + delta)) {
    return;
  }

  // 2. 立即更新 RAM 和界面，合并连续调节产生的写入
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.focus_minutes = timer.durationMinutes();
  storage.update(settings);
  PomodoroPage::refresh(timer);
}

void PomodoroApp::close() {
  StorageNvs::instance().save();
  TL_LOGI("Pomodoro closed, running=%d", timer.state() == PomodoroState::Running);
}

}
