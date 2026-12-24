#pragma once

#include <atomic>
#include <ctime>
#include <mutex>

#include "esp_err.h"
#include "platform/rtc/clock_service.hpp"

namespace t_lucky {

// RTC 保存北京时间日历。对外授时一律用 Unix 秒，倒计时另用单调时钟。
class TimeService {
public:
  static TimeService &instance();
  void init();
  bool isSupported(time_t epoch_s) const;
  DateTime now() const;
  esp_err_t setTime(time_t epoch_s);
  // 启动期注册，回调在 RTC 事务锁内，仅发布重排通知。
  void setRtcListener(void (*listener)(bool)) { listener_ = listener; }
  bool restoreIfNeeded(const DateTime &value);

private:
  TimeService() = default;
  bool applySystemTime(time_t epoch_s);

  bool timezone_ready_ = false;
  std::atomic<bool> valid_{false};
  void (*listener_)(bool) = nullptr;
};

}
