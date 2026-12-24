// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once

#include <cstdint>
#include <mutex>
#include <atomic>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "platform/rtc/date_time.hpp"

namespace t_lucky {

// Hardware calendar only; caller owns timezone and system-clock synchronization.
class ClockService {
public:
  static constexpr int tMinYear = 2024;
  static constexpr int tMaxYear = 2099;
  static ClockService &instance();
  bool init(i2c_master_bus_handle_t bus);
  // 返回值表示通信是否成功，时间是否可信另看 out.valid。
  bool readRtc(DateTime &out);
  bool lastReadValid() const { return last_valid_; }
  // 校验日期时间后写入 RTC，星期由日期重新计算。
  bool writeRtc(const DateTime &value);
  static int daysInMonth(int year, int month);
  // 校时事务和整段闹钟配置共用此锁，启动期尚无并发。
  std::mutex &transactionMutex() { return transaction_mutex_; }
  bool ensureAttached();
  bool setupAlarmInput(gpio_isr_t handler, void *context);
  bool alarmLineLow() const;
  bool isAlarmTriggered(bool &triggered);
  bool disableAlarm();
  bool setAlarm(const DateTime &target);

private:
  bool readControl(uint8_t &control);
  bool writeControl(uint8_t control);
  bool writeMatches(const DateTime *target);
  std::atomic<bool> last_valid_{false};
  std::mutex transaction_mutex_;
  ClockService() = default;
  i2c_master_bus_handle_t _rtc_bus = nullptr; // 借用 BSP 常驻总线，校时或闹钟恢复时重试挂载
  i2c_master_dev_handle_t _rtc_dev = nullptr;
};
}
