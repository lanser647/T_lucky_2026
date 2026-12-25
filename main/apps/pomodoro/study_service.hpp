#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>

#include "apps/pomodoro/study_logic.hpp"

namespace t_lucky {

// 学习项与单日统计服务：LVGL 与 HTTPD 任务共同访问，由内部互斥锁保护。
class StudyService {
public:
  static StudyService &instance();

  void init();
  StudyItems items() const;
  StudyItemName itemName(uint8_t item_id) const;
  DailyStudyStats stats();

  // 检查是否跨过凌晨 04:00 学习日边界，必要时清零并持久化。
  bool syncDay(bool flush_on_change = true);

  // 记录一段有效专注时长；flush_now=true 时立即落盘。
  uint32_t recordDuration(uint8_t item_id, uint32_t duration_s, bool flush_now);

  // 由扫码设置接口调用：校验 8 个项目名、字库覆盖并立即写入 NVS。
  bool updateItemsFromJson(const char *json, size_t length, char *err_buf, size_t err_cap,
                           bool &storage_error);

  bool flush();

private:
  StudyService() = default;
  bool saveStatsLocked() const;
  bool saveItemsLocked() const;

  mutable std::mutex mutex_;
  StudyItems items_ = defaultStudyItems();
  DailyStudyStats stats_{};
  bool initialized_ = false;
  bool stats_dirty_ = false;
};

}
