// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once
#include <cstdint>
#include "driver/i2c_master.h"
namespace t_lucky {
struct DateTime {
  int year = 2000, month = 1, day = 1;
  int hour = 0, minute = 0, second = 0, weekday = 0;
  bool valid = false;
};
// Hardware calendar only; caller owns timezone and system-clock synchronization.
class ClockService {
public:
  static ClockService &instance();
  bool init(i2c_master_bus_handle_t bus);
  bool readRtc(DateTime &out);
  bool writeRtc(const DateTime &value);
  static int daysInMonth(int year, int month);
private:
  ClockService() = default;
  i2c_master_dev_handle_t _rtc_dev = nullptr;
};
}
