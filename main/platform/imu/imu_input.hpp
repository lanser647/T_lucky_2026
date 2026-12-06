// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once
#include "driver/i2c_master.h"
namespace t_lucky {
struct ImuSample {
  float accel_x, accel_y, accel_z;
  float gyro_x, gyro_y, gyro_z;
  float temperature;
};
// Single caller. Acceleration is m/s²; gyro is degrees/s. Caller schedules sampling.
bool initImu(i2c_master_bus_handle_t bus);
bool readImu(ImuSample &out);
}
