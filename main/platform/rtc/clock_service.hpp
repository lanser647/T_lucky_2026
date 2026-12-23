// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once
#include <cstdint>
#include "driver/i2c_master.h"
namespace t_lucky {
// 硬件日历读数，weekday 从周日 0 到周六 6。
struct DateTime {
  int year = 2000, month = 1, day = 1;
  int hour = 0, minute = 0, second = 0, weekday = 0;
  bool valid = false;
};
// Hardware calendar only; caller owns timezone and system-clock synchronization.
class ClockService {
public:
  static constexpr int tMinYear = 2024;
  static constexpr int tMaxYear = 2099;
  static ClockService &instance();
  bool init(i2c_master_bus_handle_t bus);
  // 返回值表示通信是否成功，时间是否可信另看 out.valid。
  bool readRtc(DateTime &out);
  // 校验日期时间后写入 RTC，星期由日期重新计算。
  bool writeRtc(const DateTime &value);
  static int daysInMonth(int year, int month);
private:
  ClockService() = default;
  i2c_master_bus_handle_t _rtc_bus = nullptr; // 借用 BSP 常驻总线，仅主动校时时重试挂载
  i2c_master_dev_handle_t _rtc_dev = nullptr;
};
}
