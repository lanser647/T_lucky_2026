#pragma once
#include "platform/power/battery_status.hpp"

namespace t_lucky {

enum class BatteryIcon { Unknown, Usb, Critical, Low, Normal, Charging };

inline BatteryIcon batteryIcon(const BatteryStatus &status) {
  if (!status.valid) return BatteryIcon::Unknown;
  if (!status.battery_connected) return status.vbus_in ? BatteryIcon::Usb : BatteryIcon::Unknown;
  if (status.percent < 0 || status.percent > 100) return BatteryIcon::Unknown;
  if (status.charging) return BatteryIcon::Charging;
  if (status.percent < 15) return BatteryIcon::Critical;
  return status.percent < 30 ? BatteryIcon::Low : BatteryIcon::Normal;
}

inline bool canIlluminate(const BatteryStatus &status) {
  if (!status.valid || status.limited) return false;
  if (!status.battery_connected) return status.vbus_in;
  return status.percent >= 15 && status.percent <= 100 && status.batt_mv > 0;
}

}
