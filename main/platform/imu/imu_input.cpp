// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "imu_input.hpp"
#ifdef M_PI
#undef M_PI
#endif
#include "qmi8658.h"
namespace t_lucky {
namespace {
// 随板驱动单笔等待 1000 ms，按键共用任务只允许短等待。
constexpr int tTimeoutMs = 12;
i2c_master_dev_handle_t device = nullptr;

bool readRegisters(uint8_t reg, uint8_t *data, size_t length) {
  return device && i2c_master_transmit_receive(device, &reg, 1, data, length, tTimeoutMs) == ESP_OK;
}

bool writeRegister(uint8_t reg, uint8_t value) {
  uint8_t bytes[] = {reg, value};
  return device && i2c_master_transmit(device, bytes, sizeof(bytes), tTimeoutMs) == ESP_OK;
}
}

bool initImu(i2c_master_bus_handle_t bus) {
  // 1. 借用已有总线，核对 WHO_AM_I
  if (device) return true;
  i2c_device_config_t cfg{};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = QMI8658_ADDRESS_HIGH;
  cfg.scl_speed_hz = 400000;
  if (!bus || i2c_master_bus_add_device(bus, &cfg, &device) != ESP_OK) return false;

  // 2. 待机时配置地址自增、小端、±8 g 和 ±512 °/s，两个通道均为 125 Hz
  uint8_t id = 0;
  if (readRegisters(QMI8658_WHO_AM_I, &id, 1) && id == 0x05 &&
      enableImu(false) && writeRegister(QMI8658_CTRL1, 0x40) &&
      writeRegister(QMI8658_CTRL2, (QMI8658_ACCEL_RANGE_8G << 4) | QMI8658_ACCEL_ODR_125HZ) &&
      writeRegister(QMI8658_CTRL3, (QMI8658_GYRO_RANGE_512DPS << 4) | QMI8658_GYRO_ODR_125HZ)) {
    return true;
  }
  i2c_master_bus_rm_device(device);
  device = nullptr;
  return false;
}

bool enableImu(bool enabled) {
  return writeRegister(QMI8658_CTRL7, enabled ? QMI8658_ENABLE_ACCEL | QMI8658_ENABLE_GYRO : 0);
}

bool readImu(ImuSample &out) {
  // 1. 从温度低字节起连续读七组有符号数
  uint8_t ready = 0, bytes[14]{};
  if (!readRegisters(QMI8658_STATUS0, &ready, 1) || (ready & 3) != 3 ||
      !readRegisters(QMI8658_TEMP_L, bytes, sizeof(bytes))) return false;

  // 2. 量程与上方设置配对，温度是芯片温度
  const auto raw = [&](int i) { return int16_t(bytes[i] | (bytes[i + 1] << 8)); };
  constexpr float tScale = ONE_G / 4096;
  out = {raw(2) * tScale, raw(4) * tScale, raw(6) * tScale,
         raw(8) / 64.f, raw(10) / 64.f, raw(12) / 64.f, raw(0) / 256.f};
  return true;
}
}
