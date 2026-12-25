#include "apps/pomodoro/study_service.hpp"

#include <cstdio>
#include <ctime>
#include <memory>
#include <new>

#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "modules/time/time_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Study";
constexpr const char *tItemsKey = "study_items_v2";
constexpr const char *tStatsKey = "study_stats_v2";
constexpr uint32_t tRecordVersion = 2;

struct StudyItemsRecord {
  uint32_t version = tRecordVersion;
  StudyItems data{};
};

struct StudyStatsRecord {
  uint32_t version = tRecordVersion;
  DailyStudyStats data{};
};

bool hasStudyGlyph(uint32_t codepoint) {
  lv_font_glyph_dsc_t dsc{};
  return lv_font_get_glyph_dsc(&ui_study_zh_20, &dsc, codepoint, 0);
}

bool readCurrentUtc(time_t &utc_epoch_s) {
  if (!TimeService::instance().now().valid) {
    utc_epoch_s = 0;
    return false;
  }
  utc_epoch_s = std::time(nullptr);
  return utc_epoch_s > 0;
}

}

StudyService &StudyService::instance() {
  static StudyService service;
  return service;
}

void StudyService::init() {
  std::lock_guard lock(mutex_);
  if (initialized_) return;
  initialized_ = true;
  items_ = defaultStudyItems();
  stats_ = {};

  // 1. 恢复自定义学习项目，异常或缺失时回退默认 8 项
  auto &storage = StorageNvs::instance();
  StudyItemsRecord items_rec{};
  if (storage.readRecord(tItemsKey, &items_rec, sizeof(items_rec)) == RecordStatus::Loaded &&
      items_rec.version == tRecordVersion) {
    bool all_ok = true;
    StudyItems validated_items{};
    for (size_t i = 0; i < tStudyItemCount; ++i) {
      items_rec.data.items[i].text[tStudyItemNameBytes - 1] = '\0';
      if (validateStudyItemName(items_rec.data.items[i].text, validated_items.items[i],
                                hasStudyGlyph) != StudyNameError::Ok) {
        all_ok = false;
        break;
      }
    }
    if (all_ok) {
      items_ = validated_items;
      TL_LOGI("Restored 16 custom study items");
    } else {
      TL_LOGW("Invalid stored study items, using defaults");
    }
  }

  // 2. 恢复当日学习统计，并按当前北京时间对齐 04:00 学习日
  StudyStatsRecord stats_rec{};
  if (storage.readRecord(tStatsKey, &stats_rec, sizeof(stats_rec)) == RecordStatus::Loaded &&
      stats_rec.version == tRecordVersion) {
    stats_ = stats_rec.data;
    TL_LOGI("Restored study stats day=%lu", static_cast<unsigned long>(stats_.day_key));
  }
  time_t now_utc = 0;
  const bool valid = readCurrentUtc(now_utc);
  if (syncStudyDay(stats_, now_utc, valid)) {
    stats_dirty_ = true;
    saveStatsLocked();
  }
}

StudyItems StudyService::items() const {
  std::lock_guard lock(mutex_);
  return items_;
}

StudyItemName StudyService::itemName(uint8_t item_id) const {
  std::lock_guard lock(mutex_);
  return items_.items[item_id < tStudyItemCount ? item_id : 0];
}

DailyStudyStats StudyService::stats() {
  std::lock_guard lock(mutex_);
  time_t now_utc = 0;
  const bool valid = readCurrentUtc(now_utc);
  if (syncStudyDay(stats_, now_utc, valid)) {
    stats_dirty_ = true;
    saveStatsLocked();
  }
  return stats_;
}

bool StudyService::syncDay(bool flush_on_change) {
  std::lock_guard lock(mutex_);
  time_t now_utc = 0;
  const bool valid = readCurrentUtc(now_utc);
  if (!syncStudyDay(stats_, now_utc, valid)) {
    return false;
  }
  stats_dirty_ = true;
  if (flush_on_change) {
    saveStatsLocked();
  }
  TL_LOGI("Study day synced -> %lu", static_cast<unsigned long>(stats_.day_key));
  return true;
}

uint32_t StudyService::recordDuration(uint8_t item_id, uint32_t duration_s, bool flush_now) {
  std::lock_guard lock(mutex_);
  time_t now_utc = 0;
  const bool valid = readCurrentUtc(now_utc);
  const uint32_t prev_day = stats_.day_key;
  const uint32_t credited = recordStudySegment(stats_, item_id, duration_s, now_utc, valid);
  if (credited > 0 || stats_.day_key != prev_day) {
    stats_dirty_ = true;
    if (flush_now) {
      saveStatsLocked();
    }
    TL_LOGI("Recorded item=%u +%lu s (req=%lu s, day=%lu)", unsigned(item_id),
            static_cast<unsigned long>(credited), static_cast<unsigned long>(duration_s),
            static_cast<unsigned long>(stats_.day_key));
  }
  return credited;
}

bool StudyService::updateItemsFromJson(const char *json, size_t length, char *err_buf,
                                       size_t err_cap, bool &storage_error) {
  storage_error = false;
  std::unique_ptr<StudyItemsRecord> rec(new (std::nothrow) StudyItemsRecord{});
  if (!rec) {
    storage_error = true;
    if (err_buf && err_cap > 0) {
      std::snprintf(err_buf, err_cap, "内存不足，请重试");
    }
    return false;
  }
  size_t bad_idx = 0;
  StudyNameError err = StudyNameError::Ok;

  // 1. 解析并逐项校验长度与 GB2312 字库覆盖（使用堆记录减少 HTTPD 栈占用）
  if (!parseStudyItemsJson(json, length, rec->data, &bad_idx, &err, hasStudyGlyph)) {
    if (err_buf && err_cap > 0) {
      const unsigned n = static_cast<unsigned>(bad_idx + 1);
      switch (err) {
        case StudyNameError::Empty:
          std::snprintf(err_buf, err_cap, "第 %u 项不能为空", n);
          break;
        case StudyNameError::TooLong:
          std::snprintf(err_buf, err_cap, "第 %u 项超过 6 个汉字上限", n);
          break;
        case StudyNameError::UnsupportedChar:
          std::snprintf(err_buf, err_cap, "第 %u 项包含字库不支持的字符", n);
          break;
        default:
          std::snprintf(err_buf, err_cap, "数据格式无效");
          break;
      }
    }
    return false;
  }

  // 2. 先写入 NVS，成功后再更新内存快照，无需栈上备份整份项目表
  std::lock_guard lock(mutex_);
  if (!StorageNvs::instance().writeRecord(tItemsKey, rec.get(), sizeof(*rec))) {
    TL_LOGW("Save study items failed");
    storage_error = true;
    if (err_buf && err_cap > 0) {
      std::snprintf(err_buf, err_cap, "保存失败，请重试");
    }
    return false;
  }
  items_ = rec->data;
  TL_LOGI("Updated 16 study items via portal");
  return true;
}

bool StudyService::flush() {
  std::lock_guard lock(mutex_);
  if (!stats_dirty_) return true;
  return saveStatsLocked();
}

bool StudyService::saveStatsLocked() const {
  StudyStatsRecord rec{};
  rec.version = tRecordVersion;
  rec.data = stats_;
  const bool ok = StorageNvs::instance().writeRecord(tStatsKey, &rec, sizeof(rec));
  if (ok) {
    const_cast<StudyService *>(this)->stats_dirty_ = false;
  } else {
    TL_LOGW("Save study stats failed");
  }
  return ok;
}

}
