#include "modules/time/time_service.hpp"

#include <cerrno>
#include <cstdlib>
#include <sys/time.h>

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Time";

DateTime toLocalTime(time_t epoch_s) {
  // 1. 拒绝硬件年份窗口外的时间，不手动叠加时差
  std::tm local{};
  if (epoch_s <= 0 || !localtime_r(&epoch_s, &local) ||
      local.tm_year < ClockService::tMinYear - 1900 ||
      local.tm_year > ClockService::tMaxYear - 1900) {
    return {};
  }

  // 2. 从同一个瞬间取出全部日历字段
  return {local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
          local.tm_hour, local.tm_min, local.tm_sec, local.tm_wday, true};
}

time_t toEpoch(const DateTime &value) {
  std::tm local{};
  local.tm_year = value.year - 1900;
  local.tm_mon = value.month - 1;
  local.tm_mday = value.day;
  local.tm_hour = value.hour;
  local.tm_min = value.minute;
  local.tm_sec = value.second;
  return std::mktime(&local);
}

}

TimeService &TimeService::instance() {
  static TimeService service;
  return service;
}

void TimeService::init() {
  // 1. 仅在启动时设定时区，POSIX 的负号表示东八区
  if (timezone_ready_) {
    return;
  }
  if (setenv("TZ", "CST-8", 1) != 0) {
    TL_LOGE("Cannot set timezone, errno=%d", errno);
    return;
  }
  tzset();
  timezone_ready_ = true;

  // 2. 分开处理硬件不可读和日历不可信
  DateTime value;
  if (!ClockService::instance().readRtc(value)) {
    TL_LOGW("RTC unavailable");
    return;
  }
  if (!value.valid) {
    TL_LOGW("RTC time invalid, sync required");
    return;
  }

  // 3. 从本地日历恢复系统时钟
  if (applySystemTime(toEpoch(value))) {
    TL_LOGI("Restored %04d-%02d-%02d %02d:%02d:%02d CST", value.year, value.month,
             value.day, value.hour, value.minute, value.second);
  }
}

bool TimeService::isSupported(time_t epoch_s) const {
  return timezone_ready_ && toLocalTime(epoch_s).valid;
}

DateTime TimeService::now() const {
  return valid_.load() ? toLocalTime(std::time(nullptr)) : DateTime{};
}

bool TimeService::applySystemTime(time_t epoch_s) {
  // 1. 只有系统调用成功才发布有效状态
  timeval value{};
  value.tv_sec = epoch_s;
  if (epoch_s <= 0) {
    TL_LOGE("Invalid system clock input");
    return false;
  }
  if (settimeofday(&value, nullptr) != 0) {
    TL_LOGE("System clock update failed, RTC may differ, errno=%d", errno);
    return false;
  }

  // 2. 读者只访问原子标志和系统时钟，不等待 RTC 事务
  valid_.store(true);
  return true;
}

bool TimeService::restoreIfNeeded(const DateTime &value) {
  return valid_ || (timezone_ready_ && value.valid && applySystemTime(toEpoch(value)));
}

esp_err_t TimeService::setTime(time_t epoch_s) {
  // 1. 串行化校时和闹钟配置，校验时区和时间范围
  auto &rtc = ClockService::instance();
  if (!timezone_ready_) {
    TL_LOGE("Cannot set time: timezone unavailable");
    return ESP_ERR_INVALID_STATE;
  }
  const auto target = toLocalTime(epoch_s);
  if (!target.valid) {
    TL_LOGW("Invalid local date");
    return ESP_ERR_INVALID_ARG;
  }

  // 2. 写入本地日历，读回前不动原系统时间
  TL_LOGI("Requested time: %04d-%02d-%02d %02d:%02d:%02d UTC+8", target.year, target.month,
          target.day, target.hour, target.minute, target.second);
  const auto finish = [this](esp_err_t result) {
    if (listener_) {
      listener_(result == ESP_OK);
    }
    return result;
  };
  std::lock_guard lock(rtc.transactionMutex());
  if (!rtc.writeRtc(target)) {
    return finish(ESP_FAIL);
  }

  // 3. 按秒比较，允许写后跨秒甚至跨日
  DateTime saved;
  if (!rtc.readRtc(saved) || !saved.valid) {
    TL_LOGE("RTC readback failed");
    return finish(ESP_FAIL);
  }
  const auto verified_s = toEpoch(saved);
  if (verified_s != epoch_s && verified_s != epoch_s + 1) {
    TL_LOGE("RTC verification mismatch");
    return finish(ESP_FAIL);
  }

  // 4. 使用确认过的读数授时，失败时 RTC 可能已更新
  TL_LOGI("RTC verification successful");
  if (!applySystemTime(verified_s)) {
    return finish(ESP_FAIL);
  }
  TL_LOGI("System clock updated");
  return finish(ESP_OK);
}

}
