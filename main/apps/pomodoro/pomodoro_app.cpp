#include "apps/pomodoro/pomodoro_app.hpp"

#include "apps/pomodoro/study_service.hpp"
#include "esp_timer.h"
#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "ui/pages/pomodoro_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Pomodoro";
constexpr uint32_t tCheckMs = 250;
constexpr uint64_t tCheckpointMs = 180000; // 运行期间每 3 分钟写一次检查点

PomodoroTimer timer;
lv_timer_t *check_timer = nullptr;
uint8_t active_item = 0;
uint64_t last_checkpoint_ms = 0;
bool initialized = false;

uint64_t nowMs() {
  return static_cast<uint64_t>(esp_timer_get_time()) / 1000;
}

void ensureInit() {
  if (initialized) return;
  initialized = true;
  StudyService::instance().init();
  const auto settings = StorageNvs::instance().settings();
  active_item = settings.study_item < tStudyItemCount ? settings.study_item : 0;
  timer.setDurationMinutes(settings.focus_minutes);
  timer.setMode(settings.pomodoro_mode == 1 ? PomodoroMode::Countup : PomodoroMode::Countdown);
}

bool settleElapsed(bool flush_now) {
  const uint32_t delta_s = timer.takeUnsettledSeconds();
  if (delta_s == 0) {
    return false;
  }
  StudyService::instance().recordDuration(active_item, delta_s, flush_now);
  return true;
}

void notifyCompletion() {
  // 1. 结算本轮剩余未入账秒数并停止周期检查
  settleElapsed(true);
  if (check_timer) {
    lv_timer_pause(check_timer);
  }
  const bool queued = SoundService::instance().play(SoundEffect::Complete);

  // 2. 记录提交结果并刷新统计与计时页
  PomodoroPage::refreshStats();
  TL_LOGI("Finished, item=%u count=%lu reminder=%s", unsigned(active_item),
          static_cast<unsigned long>(timer.completedCount()), queued ? "queued" : "unavailable");
}

void onCheckTimer(lv_timer_t *) {
  const auto now_ms = nowMs();
  if (timer.tick(now_ms)) {
    notifyCompletion();
  } else if (timer.state() == PomodoroState::Running && now_ms - last_checkpoint_ms >= tCheckpointMs) {
    last_checkpoint_ms = now_ms;
    if (settleElapsed(true)) {
      PomodoroPage::refreshStats();
    }
  }
  PomodoroPage::refresh(timer);
}

}

void PomodoroApp::open() {
  // 1. 首次打开恢复配置并建立唯一的跨页后台计时器
  ensureInit();
  if (!check_timer) {
    check_timer = lv_timer_create(onCheckTimer, tCheckMs, nullptr);
    if (!check_timer) {
      TL_LOGE("Create focus timer failed");
      return;
    }
    lv_timer_pause(check_timer);
  }
  StudyService::instance().syncDay();

  // 2. 创建三页番茄钟并补齐离页期间的计时状态
  auto *screen = PomodoroPage::create();
  if (!screen) {
    TL_LOGE("Create focus page failed");
    return;
  }
  onCheckTimer(check_timer);
  PomodoroPage::refreshItems();
  PomodoroPage::refreshStats();
  lv_screen_load(screen);
  TL_LOGI("Pomodoro opened, item=%u mode=%u", unsigned(active_item), unsigned(timer.mode()));
}

void PomodoroApp::toggle() {
  ensureInit();
  // 1. 暂停时先补齐最后一段，并结算未入账时长立即落盘
  const auto now_ms = nowMs();
  if (timer.state() == PomodoroState::Running) {
    if (timer.pause(now_ms)) {
      notifyCompletion();
    } else {
      if (check_timer) lv_timer_pause(check_timer);
      if (settleElapsed(true)) {
        PomodoroPage::refreshStats();
      }
      TL_LOGI("Paused");
    }
  } else {
    // 2. 新一轮或继续都从当前单调时间起算，刷新检查点基准
    const bool resume = timer.state() == PomodoroState::Paused;
    timer.start(now_ms);
    last_checkpoint_ms = now_ms;
    if (check_timer) {
      lv_timer_reset(check_timer);
      lv_timer_resume(check_timer);
    }
    TL_LOGI("%s, mode=%u duration=%u min item=%u", resume ? "Resumed" : "Started",
            unsigned(timer.mode()), unsigned(timer.durationMinutes()), unsigned(active_item));
  }

  // 3. 同步计时视图
  PomodoroPage::refresh(timer);
}

void PomodoroApp::finish() {
  ensureInit();
  // 1. 补齐至当前时刻，若刚好自然到期则走完成路径；否则按提前/手动结束结算有效时长
  const auto now_ms = nowMs();
  if (timer.tick(now_ms)) {
    notifyCompletion();
  } else {
    if (check_timer) lv_timer_pause(check_timer);
    settleElapsed(true);
  }

  // 2. 回到待开始状态，不额外增加完整番茄轮数
  timer.reset();
  PomodoroPage::refresh(timer);
  PomodoroPage::refreshStats();
  TL_LOGI("Session finished/reset");
}

void PomodoroApp::adjust(bool increase) {
  ensureInit();
  // 1. 仅倒计时空闲/已完成时可调时
  if (timer.mode() != PomodoroMode::Countdown) {
    return;
  }
  const int delta = increase ? PomodoroTimer::tStepMinutes : -PomodoroTimer::tStepMinutes;
  if (!timer.setDurationMinutes(timer.durationMinutes() + delta)) {
    return;
  }

  // 2. 立即更新配置缓存与界面
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.focus_minutes = timer.durationMinutes();
  storage.update(settings);
  PomodoroPage::refresh(timer);
}

bool PomodoroApp::setMode(PomodoroMode mode) {
  ensureInit();
  if (!timer.setMode(mode)) {
    return false;
  }
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.pomodoro_mode = static_cast<uint8_t>(mode);
  storage.update(settings);
  PomodoroPage::refresh(timer);
  TL_LOGI("Mode switched -> %s", mode == PomodoroMode::Countdown ? "Countdown" : "Countup");
  return true;
}

bool PomodoroApp::selectItem(uint8_t item_id) {
  ensureInit();
  if (item_id >= tStudyItemCount ||
      timer.state() == PomodoroState::Running || timer.state() == PomodoroState::Paused) {
    return false;
  }
  active_item = item_id;
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.study_item = active_item;
  storage.update(settings);
  storage.save();
  PomodoroPage::refreshItems();
  PomodoroPage::refresh(timer);
  TL_LOGI("Selected study item=%u", unsigned(active_item));
  return true;
}

uint8_t PomodoroApp::selectedItem() {
  ensureInit();
  return active_item;
}

PomodoroState PomodoroApp::state() {
  ensureInit();
  return timer.state();
}

void PomodoroApp::onItemsUpdated() {
  PomodoroPage::refreshItems();
  PomodoroPage::refreshStats();
  if (initialized) {
    PomodoroPage::refresh(timer);
  }
}

void PomodoroApp::close() {
  StorageNvs::instance().save();
  StudyService::instance().flush();
  TL_LOGI("Pomodoro closed, running=%d", timer.state() == PomodoroState::Running);
}

void PomodoroApp::prepareShutdown() {
  if (!initialized) return;
  if (timer.state() == PomodoroState::Running) {
    timer.tick(nowMs());
    if (check_timer) lv_timer_pause(check_timer);
  }
  settleElapsed(false);
}

void PomodoroApp::resumeAfterShutdown() {
  if (!initialized || timer.state() != PomodoroState::Running || !check_timer) return;
  lv_timer_resume(check_timer);
  TL_LOGI("Pomodoro timer resumed after aborted shutdown");
}

bool PomodoroApp::flush() {
  return StudyService::instance().flush();
}

}
