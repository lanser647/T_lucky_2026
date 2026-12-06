// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once
#include <cstdint>
#include <cstddef>
#include "driver/i2c_master.h"
#include "platform/button/db_button_logic.hpp"
namespace t_lucky {
struct BatteryStatus {
  bool pmu_present = false, battery_connected = false, vbus_in = false, charging = false;
  int percent = 100;
  uint16_t batt_mv = 0;
};
// Call serially from one hardware task; polling refreshes the cached snapshot.
class PowerService {
public:
  static PowerService &instance();
  bool init(i2c_master_bus_handle_t bus);
  void pollPmu();
  ButtonPress pollPowerKey();
  bool powerOff();
  [[noreturn]] void reboot();
  BatteryStatus getBatteryStatus() const { return _battery; }
private:
  PowerService() = default;
  bool configurePowerKey();
  bool regRead(uint8_t reg, uint8_t *buf, size_t len);
  bool regWrite(uint8_t reg, uint8_t value);
  i2c_master_dev_handle_t _pmu_dev = nullptr;
  BatteryStatus _battery{};
  bool _power_key_ready = false;
};
}
