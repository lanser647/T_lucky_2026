// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "clock_service.hpp"

#include "esp_log.h"

namespace t_lucky {

namespace {
constexpr const char *TAG = "TL:Clock";
constexpr uint8_t kPcf85063Addr = 0x51;
constexpr uint8_t kRegSeconds = 0x04;
constexpr int kI2cTimeoutMs = 100;

uint8_t bcdToDec(uint8_t bcd)
{
    return static_cast<uint8_t>(((bcd >> 4) * 10) + (bcd & 0x0F));
}

uint8_t decToBcd(uint8_t dec)
{
    return static_cast<uint8_t>(((dec / 10) << 4) | (dec % 10));
}

int computeWeekday(int y, int m, int d)
{
    // 1. 将一、二月按上一年计算，处理闰年偏移
    static constexpr int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) {
        y -= 1;
    }

    // 2. 结合月份偏移计算星期，周日为 0
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

}

ClockService &ClockService::instance()
{
    static ClockService s_inst;
    return s_inst;
}

bool ClockService::init(i2c_master_bus_handle_t i2c_bus)
{
    // 1. 检查 RTC 初始化状态和共享 I²C 总线
    if (_rtc_dev) return true;

    if (i2c_bus == nullptr) {
        ESP_LOGW(TAG, "I2C bus handle is NULL, running without hardware RTC");
        return false;
    }

    // 2. 以 400 kHz 将 PCF85063A 接入总线
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = kPcf85063Addr;
    dev_cfg.scl_speed_hz = 400000;

    if (i2c_master_bus_add_device(i2c_bus, &dev_cfg, &_rtc_dev) != ESP_OK) {
        ESP_LOGW(TAG, "Failed to attach PCF85063A on I2C");
        return false;
    }

    // 3. 试读日历寄存器，通信失败时移除设备
    DateTime dt{};
    if (readRtc(dt)) return true;
    i2c_master_bus_rm_device(_rtc_dev);
    _rtc_dev = nullptr;
    return false;
}

bool ClockService::readRtc(DateTime &out)
{
    // 1. 检查 RTC 句柄，从秒寄存器起连续读取 7 字节
    if (!_rtc_dev) {
        return false;
    }
    uint8_t reg = kRegSeconds;
    uint8_t raw[7] = {};
    esp_err_t err = i2c_master_transmit_receive(_rtc_dev, &reg, 1, raw, sizeof(raw), kI2cTimeoutMs);
    if (err != ESP_OK) {
        return false;
    }

    // 2. 提取停振标志，将 BCD 日期和时间转为十进制
    const bool os_stopped = (raw[0] & 0x80) != 0;
    out.second = bcdToDec(raw[0] & 0x7F);
    out.minute = bcdToDec(raw[1] & 0x7F);
    out.hour = bcdToDec(raw[2] & 0x3F);
    out.day = bcdToDec(raw[3] & 0x3F);
    out.weekday = raw[4] & 0x07;
    out.month = bcdToDec(raw[5] & 0x1F);
    out.year = 2000 + bcdToDec(raw[6]);

    // 3. 根据停振标志和日期时间范围判断读数是否有效
    out.valid = !os_stopped &&
                out.year >= 2024 && out.year <= 2099 &&
                out.month >= 1 && out.month <= 12 &&
                out.day >= 1 && out.day <= daysInMonth(out.year, out.month) &&
                out.hour >= 0 && out.hour <= 23 &&
                out.minute >= 0 && out.minute <= 59 &&
                out.second >= 0 && out.second <= 59;

    // 4. 读数有效时按日期重新计算星期
    if (out.valid) {
        out.weekday = computeWeekday(out.year, out.month, out.day);
    }
    return true;
}

bool ClockService::writeRtc(const DateTime &dt)
{
    // 1. 检查 RTC 句柄和日期时间范围
    if (!_rtc_dev) {
        return false;
    }
    if (dt.year < 2024 || dt.year > 2099 || dt.month < 1 || dt.month > 12 ||
        dt.day < 1 || dt.day > daysInMonth(dt.year, dt.month) ||
        dt.hour < 0 || dt.hour > 23 || dt.minute < 0 || dt.minute > 59 ||
        dt.second < 0 || dt.second > 59) return false;

    // 2. 按寄存器顺序编码日期时间，并根据日期计算星期
    uint8_t buf[8] = {};
    buf[0] = kRegSeconds;
    buf[1] = decToBcd(static_cast<uint8_t>(dt.second)) & 0x7F;
    buf[2] = decToBcd(static_cast<uint8_t>(dt.minute));
    buf[3] = decToBcd(static_cast<uint8_t>(dt.hour));
    buf[4] = decToBcd(static_cast<uint8_t>(dt.day));
    buf[5] = static_cast<uint8_t>(computeWeekday(dt.year, dt.month, dt.day) & 0x07);
    buf[6] = decToBcd(static_cast<uint8_t>(dt.month));
    buf[7] = decToBcd(static_cast<uint8_t>(dt.year >= 2000 ? dt.year - 2000 : 26));

    // 3. 从秒寄存器开始一次写入日历数据
    esp_err_t err = i2c_master_transmit(_rtc_dev, buf, sizeof(buf), kI2cTimeoutMs);
    return err == ESP_OK;
}

int ClockService::daysInMonth(int year, int month)
{
    // 1. 检查月份范围，非法月份沿用默认值 31 天
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 31;
    }

    // 2. 二月按闰年规则计算，其他月份查表返回
    if (month == 2) {
        const bool leap = ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return kDays[month - 1];
}

}
