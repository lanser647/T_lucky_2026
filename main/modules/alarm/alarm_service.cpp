#include "modules/alarm/alarm_service.hpp"

#include <algorithm>

#include "esp_attr.h"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "modules/time/time_service.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Alarm";
constexpr const char *tKey = "alarms_v2";
constexpr const char *tLegacyKey = "alarms_v1";
constexpr uint32_t tVersion = 2;
constexpr uint32_t tRtcInterrupt = 1U << 0;
constexpr uint32_t tConfigChanged = 1U << 1;
constexpr uint32_t tTimeChanged = 1U << 2;
constexpr uint32_t tStart = 1U << 3;
constexpr TickType_t tRetry = pdMS_TO_TICKS(15000);
// 避免 32 位 pdMS_TO_TICKS 先将数亿毫秒乘以 tick 频率。
constexpr uint32_t tWeekSeconds = 7 * 86400;
constexpr TickType_t tTicksPerSecond = pdMS_TO_TICKS(1000);
static_assert(uint64_t(tWeekSeconds) * tTicksPerSecond < portMAX_DELAY);
constexpr uint32_t tStackBytes = 4096;
constexpr UBaseType_t tPriority = 3;

struct AlarmRecord {
  uint32_t version = tVersion;
  AlarmList list;
};

struct LegacyAlarm {
  uint32_t once_at;
  uint32_t last_fired;
  uint8_t hour;
  uint8_t minute;
  uint8_t weekdays;
  uint8_t enabled;
};

struct LegacyAlarmRecord {
  uint32_t version;
  uint32_t count;
  LegacyAlarm items[tMaxAlarms];
};
static_assert(sizeof(LegacyAlarmRecord) == 68);

uint32_t systemSeconds() {
  return AlarmScheduler::seconds(TimeService::instance().now());
}

}

AlarmService &AlarmService::instance() {
  static AlarmService service;
  return service;
}

void alarm_init() {
  AlarmService::instance().init();
}

void AlarmService::init() {
  // 1. 系统启动任务读一次，读取故障时不覆盖已有数据
  if (task_) {
    return;
  }
  AlarmRecord record{};
  const auto status = StorageNvs::instance().readRecord(tKey, &record, sizeof(record));
  if (status == RecordStatus::Error) {
    TL_LOGE("Alarm storage inaccessible, alarms disabled");
    return;
  }
  if (status == RecordStatus::Loaded && record.version == tVersion && AlarmScheduler::valid(record.list)) {
    list_ = record.list;
  } else if (status == RecordStatus::Missing) {
    LegacyAlarmRecord legacy{};
    if (StorageNvs::instance().readRecord(tLegacyKey, &legacy, sizeof(legacy)) == RecordStatus::Loaded &&
        legacy.version == 1 && legacy.count <= tMaxAlarms) {
      AlarmList migrated{};
      migrated.count = legacy.count;
      for (unsigned i = 0; i < legacy.count; ++i) {
        const auto &old = legacy.items[i];
        migrated.items[i] = {old.once_at, old.last_fired, old.hour, old.minute,
                             old.weekdays, old.enabled, AlarmTone::Energetic};
      }
      if (AlarmScheduler::valid(migrated)) {
        list_ = migrated;
        dirty_ = true;
        TL_LOGI("Migrated %u legacy alarms to v2", unsigned(list_.count));
      }
    }
  } else {
    TL_LOGW("Invalid alarm record, using empty list until edited");
  }
  TL_LOGI("Restored %u alarms", unsigned(list_.count));

  // 2. 常驻任务先等启动位，确保句柄和校时监听都已发布
  if (xTaskCreate(alarmTask, "alarm_task", tStackBytes, this, tPriority, &task_) != pdPASS) {
    task_ = nullptr;
    TL_LOGE("Create alarm_task failed");
    return;
  }
  TimeService::instance().setRtcListener(onClockChanged);
  xTaskNotify(task_, tStart, eSetBits);
  TL_LOGI("alarm_task started, stack=%u B priority=%u", unsigned(tStackBytes), unsigned(tPriority));
}

AlarmSnapshot AlarmService::snapshot() {
  std::lock_guard lock(mutex_);
  return {list_, ready_.load(), saved_};
}

void AlarmService::changed(uint32_t now) {
  dirty_ = true;
  if (!edited_at_) {
    edited_at_ = now;
  }
  xTaskNotify(task_, tConfigChanged, eSetBits);
}

bool AlarmService::save(unsigned index, Alarm alarm) {
  // 1. 确认日历有效，生成一次性日期或检查重复规则
  const auto now = systemSeconds();
  if (!task_ || !AlarmScheduler::prepare(alarm, now)) {
    return false;
  }

  // 2. 复制草稿并通知后台重新调度
  std::lock_guard lock(mutex_);
  if (index > list_.count || index >= tMaxAlarms) {
    return false;
  }
  const bool add = index == list_.count;
  if (add) {
    ++list_.count;
  }
  list_.items[index] = alarm;
  changed(now);
  TL_LOGI("%s alarm %u %02u:%02u mask=0x%02x", add ? "Added" : "Edited", index,
          unsigned(alarm.hour), unsigned(alarm.minute), unsigned(alarm.weekdays));
  return true;
}

bool AlarmService::enable(unsigned index, bool enabled) {
  // 1. 再次启用时，一次性闹钟重新取得未来日期
  std::lock_guard lock(mutex_);
  if (!task_ || index >= list_.count) {
    return false;
  }
  auto alarm = list_.items[index];
  const auto now = systemSeconds();
  if (enabled && !alarm.weekdays && !AlarmScheduler::prepare(alarm, now)) {
    return false;
  }

  // 2. 重复闹钟保留上次已响时间
  alarm.enabled = enabled;
  list_.items[index] = alarm;
  changed(now);
  TL_LOGI("Alarm %u %s", index, enabled ? "enabled" : "disabled");
  return true;
}

bool AlarmService::remove(unsigned index) {
  // 1. 收拢固定数组，末尾恢复默认
  std::lock_guard lock(mutex_);
  if (!task_ || index >= list_.count) {
    return false;
  }
  for (unsigned i = index + 1; i < list_.count; ++i) {
    list_.items[i - 1] = list_.items[i];
  }

  // 2. 提交变更
  list_.items[--list_.count] = {};
  changed(systemSeconds());
  TL_LOGI("Deleted alarm %u", index);
  return true;
}

bool AlarmService::persist() {
  // 1. 只在锁内取副本，写入期间的编辑会再次设置 dirty_
  AlarmRecord record;
  {
    std::lock_guard lock(mutex_);
    if (!dirty_) {
      return true;
    }
    record.list = list_;
    dirty_ = false;
  }

  // 2. 当前任务独占 alarms_v2，写失败保留待提交状态
  const bool ok = StorageNvs::instance().writeRecord(tKey, &record, sizeof(record));
  std::lock_guard lock(mutex_);
  saved_ = ok;
  dirty_ |= !ok;
  return ok;
}

void IRAM_ATTR AlarmService::onInterrupt(void *context) {
  BaseType_t woken = pdFALSE;
  xTaskNotifyFromISR(static_cast<TaskHandle_t>(context), tRtcInterrupt, eSetBits, &woken);
  if (woken) {
    portYIELD_FROM_ISR();
  }
}

void AlarmService::onClockChanged(bool success) {
  // 1. 调用者持有 RTC 锁，废弃旧目标，不能把跨过的时间当成迟到中断
  auto &service = instance();
  service.target_ = 0;
  service.startup_ = false;
  service.sync_failed_ = !success;
  {
    std::lock_guard lock(service.mutex_);
    service.edited_at_ = 0;
  }

  // 2. 唤醒任务，调用者退出校时事务后才可重新配置
  xTaskNotify(service.task_, tTimeChanged, eSetBits);
}

uint32_t AlarmService::settle(uint32_t now, uint32_t due) {
  // 1. 编辑通知如果卡在整分边界，补查编辑当时已经设定的那个目标
  std::lock_guard lock(mutex_);
  if (edited_at_ && edited_at_ < now && now - edited_at_ < 60) {
    const auto candidate = AlarmScheduler::earliest(list_, edited_at_);
    if (candidate && candidate <= now) {
      due = candidate;
    }
  }
  edited_at_ = 0;

  // 2. 只消费当前目标，多个同刻响铃合并，过期的一次性闹钟静默关闭
  AlarmTone tone = AlarmTone::Energetic;
  if (due && now >= due && now - due < 60 && AlarmScheduler::fire(list_, due, &tone)) {
    dirty_ = true;
    ring_pending_.fetch_or(tone == AlarmTone::Energetic ? 2U : 1U);
    TL_LOGI("Alarm due, tone=%u posted to UI", unsigned(tone));
  }
  dirty_ |= AlarmScheduler::expirePast(list_, now);
  return AlarmScheduler::earliest(list_, now);
}

TickType_t AlarmService::schedule(uint32_t events) {
  // 1. 与写钟、读回、系统授时串行，先读取 AF，再取日历
  auto &rtc = ClockService::instance();
  std::lock_guard transaction(rtc.transactionMutex());
  if (events & tTimeChanged) {
    TL_LOGI("Reschedule after time sync, verified=%d", !sync_failed_);
  }
  bool af = false;
  DateTime date;
  if (!rtc.ensureAttached() || !rtc.isAlarmTriggered(af) || !rtc.readRtc(date)) {
    ready_ = false;
    return tRetry;
  }
  const auto now = AlarmScheduler::seconds(date);
  if ((events & tRtcInterrupt) || af) {
    TL_LOGI("RTC interrupt AF=%d low=%d", af, rtc.alarmLineLow());
  }

  // 2. 无效日历不消费记录。校时失败且硬件与系统不同步时等待重新校准
  const auto system = systemSeconds();
  if (sync_failed_ && system && now && std::max(system, now) - std::min(system, now) <= 2) {
    sync_failed_ = false;
  }
  if (!now || sync_failed_ || !TimeService::instance().restoreIfNeeded(date)) {
    target_ = 0;
    startup_ = false;
    ready_ = false;
    rtc.disableAlarm();
    return tRetry;
  }

  // 3. 上电已有 AF 只核对本分钟。正常运行必须核对含年月的原定目标
  uint32_t due = startup_ && af ? now - now % 60 : target_;
  startup_ = false;
  if (due && now >= due && !af) {
    TL_LOGW("RTC target passed without AF, checking deadline");
  }
  target_ = settle(now, due);

  // 4. 先清旧 AF，再启用最近目标。没有目标时完全停用
  if (!target_) {
    ready_ = rtc.disableAlarm();
    if (ready_) {
      TL_LOGI("RTC alarm disabled, AF cleared");
      return portMAX_DELAY;
    }
    return tRetry;
  }
  const auto target = AlarmScheduler::dateTime(target_);
  if (!rtc.setAlarm(target) || !rtc.readRtc(date) || !date.valid) {
    ready_ = false;
    return tRetry;
  }
  ready_ = true;
  TL_LOGI("RTC armed %04d-%02d-%02d %02d:%02d:00", target.year, target.month,
          target.day, target.hour, target.minute);

  // 5. 配置跨秒时立即重查。低电平可能由其他共享标志保持，避免持续空转
  const auto after = AlarmScheduler::seconds(date);
  if (after >= target_) {
    return pdMS_TO_TICKS(10);
  }
  if (rtc.alarmLineLow()) {
    TL_LOGW("RTC INT still low after arming");
  }
  // 正常由下降沿唤醒，目标后 2 秒兜底丢边沿；远期日期按一周封顶防止节拍溢出。
  const uint32_t wait_s = std::min<uint32_t>(target_ - after + 2, tWeekSeconds);
  return wait_s * tTicksPerSecond;
}

void AlarmService::preparePowerOff(bool pause) {
  if (pause) parked_ = false;
  pause_ = pause;
  if (task_) xTaskNotify(task_, tConfigChanged, eSetBits);
  else parked_ = pause;
}

void AlarmService::alarmTask(void *context) {
  auto &service = *static_cast<AlarmService *>(context);
  uint32_t events = 0;
  TickType_t wait = portMAX_DELAY;
  bool input_ready = false;
  for (;;) {
    // 1. 通知位可以合并，配置始终以共享快照为准
    events = 0;
    xTaskNotifyWait(0, UINT32_MAX, &events, wait);
    if (service.pause_) {
      // 持久化完成后才应答，暂停期间不取 RTC 锁。恢复通知会重新核对 AF。
      service.parked_ = service.persist();
      wait = service.parked_ ? portMAX_DELAY : pdMS_TO_TICKS(500);
      continue;
    }
    service.parked_ = false;
    if (!input_ready) {
      input_ready = ClockService::instance().setupAlarmInput(onInterrupt, xTaskGetCurrentTaskHandle());
    }

    // 2. 先处理硬件，释放 RTC 锁后再提交配置，失败限频重试
    wait = input_ready ? service.schedule(events) : tRetry;
    if (!service.persist()) {
      wait = std::min(wait, tRetry);
    }
  }
}

}
