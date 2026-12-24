#pragma once
#include <cstdint>

namespace t_lucky {

struct BatteryStatus {
  bool pmu_present = false;
  bool valid = false;
  bool battery_connected = false;
  bool vbus_in = false;
  bool charging = false;
  bool full = false;
  bool limited = false;
  int percent = -1;
  uint16_t batt_mv = 0;
};

}
