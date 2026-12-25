#include "modules/power/power_manager.hpp"

#include <atomic>
#include <mutex>

#include "bsp/esp-bsp.h"
#include "esp_timer.h"
#include "modules/alarm/alarm_service.hpp"
#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "modules/time_sync/time_sync_service.hpp"
#include "platform/power/power_service.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:PowerMgr";
std::mutex snapshot_mutex;
BatteryStatus battery;
uint64_t battery_ms = 0;
ImuSample sample{};
uint64_t sample_ms = 0;
std::atomic<uint8_t> imu_clients{0};

std::atomic<PowerStage> stage{PowerStage::Idle};
bool restarting = false;
bool (*flush_game)() = nullptr;
const char *failure = nullptr;
int64_t deadline_us = 0;
int64_t earliest_cut_us = 0;

void fail(const char *reason) {
  TL_LOGE("Power request failed, stage=%u", unsigned(stage.load()));
  failure = reason;
  stage = PowerStage::Failed;
}

void pollBattery(uint64_t now_ms) {
  // 1. I²C 读写时不持有快照锁
  auto &pmu = PowerService::instance();
  if (pmu.getBatteryStatus().pmu_present) pmu.pollPmu();
  else pmu.init(bsp_i2c_get_handle());
  const auto next = pmu.getBatteryStatus();

  // 2. 只在状态变化时记录，过期数据由读取方丢弃
  if (battery.valid && !next.valid) TL_LOGW("Battery status unavailable");
  if (battery.valid != next.valid || battery.vbus_in != next.vbus_in ||
      battery.battery_connected != next.battery_connected || battery.limited != next.limited) {
    TL_LOGI("PMU valid=%d USB=%d battery=%d limited=%d", next.valid, next.vbus_in,
            next.battery_connected, next.limited);
  }
  std::lock_guard lock(snapshot_mutex);
  battery = next;
  battery_ms = now_ms;
}

void pollImu(uint64_t now_ms) {
  static bool enabled = false;
  static bool fault = false;
  static uint64_t next_ms = 0;
  const bool requested = imu_clients.load() != 0;
  if (now_ms < next_ms && (requested || !enabled || fault)) return;

  // 1. 无需求后停止测量，失败限频重试
  if (!requested && !enabled) return;
  bool ok = true;
  if (enabled != requested) {
    ok = (!requested || initImu(bsp_i2c_get_handle())) && enableImu(requested);
    if (ok) {
      enabled = requested;
      TL_LOGI("IMU enabled=%d", enabled);
    }
    std::lock_guard lock(snapshot_mutex);
    sample_ms = 0;
  } else {
    // 2. 延后一轮读首帧，复制完整样本
    ImuSample fresh{};
    ok = readImu(fresh);
    std::lock_guard lock(snapshot_mutex);
    sample = fresh;
    sample_ms = ok && imu_clients.load() ? now_ms : 0;
  }
  if (!ok && !fault) TL_LOGW("IMU init, read or standby failed");
  if (ok && fault) TL_LOGI("IMU recovered");
  fault = !ok;
  next_ms = now_ms + (ok ? 200 : 2000);
}
}

void sampleHardware(uint64_t now_ms) {
  static uint64_t next_poll_ms = 0;
  static uint64_t cut_ms = 0;
  // 1. 关机时独占任务，LVGL 不再操作棋盘或写配置
  switch (stage.load()) {
    case PowerStage::Saving:
      if (!StorageNvs::instance().flushFrozen() || !flush_game()) {
        fail("存档失败，请重试");
      } else {
        TL_LOGI("Settings and game saved");
        stage = PowerStage::Muting;
      }
      return;
    case PowerStage::Cutting:
      if (!cut_ms) {
        auto &pmu = PowerService::instance();
        if (restarting) pmu.reboot();
        if (!pmu.powerOff()) {
          fail("关机失败，请检查电源");
          return;
        }
        TL_LOGI("PMU power off requested");
        cut_ms = now_ms;
      } else if (now_ms - cut_ms >= 1500) {
        cut_ms = 0;
        fail("设备仍在供电，请检查电源");
      }
      return;
    case PowerStage::Idle: break;
    default: return;
  }

  // 2. 同一轮尽量只查询一个设备
  if (now_ms >= next_poll_ms) {
    pollBattery(now_ms);
    next_poll_ms = now_ms + (battery.pmu_present ? 5000 : 60000);
  } else {
    pollImu(now_ms);
  }
}

BatteryStatus batterySnapshot() {
  std::lock_guard lock(snapshot_mutex);
  if (uint64_t(esp_timer_get_time() / 1000) - battery_ms > 11000) return {};
  return battery;
}

void requestImu(bool visible, ImuClient client) {
  const auto mask = static_cast<uint8_t>(client);
  const uint8_t prev = visible ? imu_clients.fetch_or(mask) : imu_clients.fetch_and(static_cast<uint8_t>(~mask));
  if (prev && !imu_clients.load()) {
    std::lock_guard lock(snapshot_mutex);
    sample_ms = 0;
  }
}

bool imuSnapshot(ImuSample &out) {
  std::lock_guard lock(snapshot_mutex);
  if (!sample_ms || uint64_t(esp_timer_get_time() / 1000) - sample_ms > 800) return false;
  out = sample;
  return true;
}

PowerStage powerStage() { return stage.load(); }

bool requestPower(bool reboot, bool (*save_game)()) {
  if (powerStage() != PowerStage::Idle || !save_game) return false;
  // 1. 先收回界面写入权，再请求关闭校时
  restarting = reboot;
  flush_game = save_game;
  StorageNvs::instance().freeze();
  TimeSyncService::instance().cancel();
  const auto now = esp_timer_get_time();
  earliest_cut_us = now + 500000;  // 给正在关机提示留出显示时间
  deadline_us = now + 10000000;
  TL_LOGI("Closing sync before %s", reboot ? "reboot" : "shutdown");

  // 2. 无 PMU 仍可重启
  if (!reboot && !batterySnapshot().pmu_present) fail("电源芯片不可用");
  else stage = PowerStage::Closing;
  return true;
}

void advancePower() {
  // 1. LVGL 只查询进度，不持锁等待后台清理
  if (powerStage() == PowerStage::Closing) {
    using State = TimeSyncState;
    const auto sync = TimeSyncService::instance().status();
    if (sync == State::CleanupFailed || esp_timer_get_time() >= deadline_us) {
      fail("热点尚未关闭，请重试");
    } else if (sync != State::Starting && sync != State::Waiting &&
               sync != State::Syncing && sync != State::Stopping) {
      TL_LOGI("Sync closed, saving progress");
      AlarmService::instance().preparePowerOff(true);
      SoundService::instance().preparePowerOff(true);
      deadline_us = esp_timer_get_time() + 5000000;
      stage = PowerStage::Saving;
    }
  }

  // 2. 闹钟任务写完最后一份记录、播放任务静音后才允许断电
  if (powerStage() == PowerStage::Muting) {
    if (esp_timer_get_time() >= earliest_cut_us && AlarmService::instance().isParked() &&
        SoundService::instance().isQuiet()) {
      TL_LOGI("Alarm saved, audio quiet");
      stage = PowerStage::Ready;
    } else if (esp_timer_get_time() >= deadline_us) {
      fail("保存或静音超时，请重试");
    }
  }
}

void finishPowerOff() {
  if (powerStage() == PowerStage::Ready) stage = PowerStage::Cutting;
}

const char *recoverPower() {
  if (powerStage() != PowerStage::Failed) return nullptr;
  StorageNvs::instance().thaw();
  AlarmService::instance().preparePowerOff(false);
  SoundService::instance().preparePowerOff(false);
  stage = PowerStage::Idle;
  TL_LOGI("Services resumed");
  return failure;
}
}
