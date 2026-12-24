#pragma once

namespace t_lucky {

struct DeviceInfo {
  unsigned flash_mb;
  unsigned psram_mb;
  bool rtc_valid;
};
DeviceInfo deviceInfo();
void hardware_init();

}
