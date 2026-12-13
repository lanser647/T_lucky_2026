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
  // 1. 检查初始化状态和共享 I²C 总线
  if (initialized) return true;
  if (!bus) return false;

  // 2. 按高地址初始化 QMI8658，失败时清理设备句柄
  if (qmi8658_init(&device, bus, QMI8658_ADDRESS_HIGH) != ESP_OK) {
    if (device.dev_handle) i2c_master_bus_rm_device(device.dev_handle);
    device = {};
    return false;
  }

  // 3. 将加速度量程设为 ±8 g，输出频率设为 125 Hz
  if (qmi8658_set_accel_range(&device, QMI8658_ACCEL_RANGE_8G) != ESP_OK ||
      qmi8658_set_accel_odr(&device, QMI8658_ACCEL_ODR_125HZ) != ESP_OK) {
    i2c_master_bus_rm_device(device.dev_handle);
    device = {};
    return false;
  }

  // 4. 设置加速度和角速度单位，标记设备就绪
  qmi8658_set_accel_unit_mps2(&device, true);
  qmi8658_set_gyro_unit_dps(&device, true);
  initialized = true;
  return true;
}
bool readImu(ImuSample &out) {
  // 1. 确认数据就绪后读取传感器
  bool ready = false;
  qmi8658_data_t data{};
  if (!initialized || qmi8658_is_data_ready(&device, &ready) != ESP_OK || !ready ||
      qmi8658_read_sensor_data(&device, &data) != ESP_OK) return false;

  // 2. 将三轴加速度、三轴角速度和温度写入同一份样本
  out = {data.accelX, data.accelY, data.accelZ, data.gyroX, data.gyroY, data.gyroZ, data.temperature};
  return true;
}
}
