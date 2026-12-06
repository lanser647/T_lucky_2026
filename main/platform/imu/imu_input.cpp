// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "imu_input.hpp"
#ifdef M_PI
#undef M_PI
#endif
#include "qmi8658.h"
namespace t_lucky {
namespace {
qmi8658_dev_t device{};
bool initialized = false;
}
bool initImu(i2c_master_bus_handle_t bus) {
  if (initialized) return true;
  if (!bus) return false;
  if (qmi8658_init(&device, bus, QMI8658_ADDRESS_HIGH) != ESP_OK) {
    if (device.dev_handle) i2c_master_bus_rm_device(device.dev_handle);
    device = {};
    return false;
  }
  if (qmi8658_set_accel_range(&device, QMI8658_ACCEL_RANGE_8G) != ESP_OK ||
      qmi8658_set_accel_odr(&device, QMI8658_ACCEL_ODR_125HZ) != ESP_OK) {
    i2c_master_bus_rm_device(device.dev_handle);
    device = {};
    return false;
  }
  qmi8658_set_accel_unit_mps2(&device, true);
  qmi8658_set_gyro_unit_dps(&device, true);
  initialized = true;
  return true;
}
bool readImu(ImuSample &out) {
  bool ready = false;
  qmi8658_data_t data{};
  if (!initialized || qmi8658_is_data_ready(&device, &ready) != ESP_OK || !ready ||
      qmi8658_read_sensor_data(&device, &data) != ESP_OK) return false;
  out = {data.accelX, data.accelY, data.accelZ, data.gyroX, data.gyroY, data.gyroZ, data.temperature};
  return true;
}
}
