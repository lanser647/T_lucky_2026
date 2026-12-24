// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
// Modified 2026-12-22 for probing, mode and BCD validation.
#include "clock_service.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {

namespace {
constexpr const char *tTag = "TL:RTC";
constexpr uint8_t kPcf85063Addr = 0x51;
constexpr uint8_t kRegSeconds = 0x04;
constexpr int kI2cTimeoutMs = 100;
constexpr gpio_num_t tAlarmPin = GPIO_NUM_13;
constexpr uint8_t tControl2 = 0x01;
constexpr uint8_t tAlarmStart = 0x0B;
constexpr uint8_t tAie = 0x80;
constexpr uint8_t tAf = 0x40;
constexpr uint8_t tTf = 0x08;
constexpr uint8_t tIgnore = 0x80;
constexpr uint8_t tUnsupportedModes = 0xA2; // EXT_TEST、STOP、12_24

bool isBcd(uint8_t value)
{
    return (value >> 4) <= 9 && (value & 0x0F) <= 9;
}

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
        TL_LOGW("I2C bus handle is NULL, running without hardware RTC");
        return false;
    }

    // 2. 区分地址无应答和总线故障
    _rtc_bus = i2c_bus;
    const auto probe = i2c_master_probe(i2c_bus, kPcf85063Addr, kI2cTimeoutMs);
    if (probe == ESP_ERR_NOT_FOUND) {
        TL_LOGW("RTC not detected at 0x51");
        return false;
    }
    if (probe != ESP_OK) {
        TL_LOGW("RTC probe failed: %s", esp_err_to_name(probe));
        return false;
    }

    // 3. 以 400 kHz 将 PCF85063A 接入总线
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = kPcf85063Addr;
    dev_cfg.scl_speed_hz = 400000;

    if (i2c_master_bus_add_device(i2c_bus, &dev_cfg, &_rtc_dev) != ESP_OK) {
        TL_LOGW("Failed to attach PCF85063A on I2C");
        return false;
    }

    // 4. 试读日历寄存器，通信失败时移除设备
    DateTime dt{};
    if (readRtc(dt)) return true;
    i2c_master_bus_rm_device(_rtc_dev);
    _rtc_dev = nullptr;
    return false;
}

bool ClockService::readRtc(DateTime &out)
{
    // 1. 从 Control_1 连读到年份，日历字段在同一笔事务中取出
    out = {};
    last_valid_ = false;
    if (!_rtc_dev) {
        return false;
    }
    uint8_t reg = 0;
    uint8_t registers[11] = {};
    esp_err_t err = i2c_master_transmit_receive(_rtc_dev, &reg, 1, registers, sizeof(registers), kI2cTimeoutMs);
    if (err != ESP_OK) {
        TL_LOGW("RTC read failed: %s", esp_err_to_name(err));
        return false;
    }

    // 2. 通信成功仍可能停振、处于非正常模式或含非法 BCD
    const auto *raw = registers + kRegSeconds;
    if ((raw[0] & 0x80) || (registers[0] & tUnsupportedModes)) {
        TL_LOGW("RTC invalid: OS=%u control=0x%02x", unsigned(raw[0] >> 7), unsigned(registers[0]));
        return true;
    }
    if (!isBcd(raw[0]) || !isBcd(raw[1] & 0x7F) || !isBcd(raw[2] & 0x3F) ||
        !isBcd(raw[3] & 0x3F) || !isBcd(raw[5] & 0x1F) || !isBcd(raw[6])) {
        TL_LOGW("Invalid RTC BCD");
        return true;
    }

    // 3. 解码日历并逐项核验范围
    out.second = bcdToDec(raw[0] & 0x7F);
    out.minute = bcdToDec(raw[1] & 0x7F);
    out.hour = bcdToDec(raw[2] & 0x3F);
    out.day = bcdToDec(raw[3] & 0x3F);
    out.weekday = raw[4] & 0x07;
    out.month = bcdToDec(raw[5] & 0x1F);
    out.year = 2000 + bcdToDec(raw[6]);

    out.valid = out.year >= tMinYear && out.year <= tMaxYear &&
                out.month >= 1 && out.month <= 12 &&
                out.day >= 1 && out.day <= daysInMonth(out.year, out.month) &&
                out.hour >= 0 && out.hour <= 23 &&
                out.minute >= 0 && out.minute <= 59 &&
                out.second >= 0 && out.second <= 59;

    // 4. 读数有效时按日期重新计算星期
    if (out.valid) {
        out.weekday = computeWeekday(out.year, out.month, out.day);
        last_valid_ = true;
    }
    return true;
}

bool ClockService::writeRtc(const DateTime &dt)
{
    // 1. 校验日期时间，启动时未挂载成功则重试一次
    if (dt.year < tMinYear || dt.year > tMaxYear || dt.month < 1 || dt.month > 12 ||
        dt.day < 1 || dt.day > daysInMonth(dt.year, dt.month) ||
        dt.hour < 0 || dt.hour > 23 || dt.minute < 0 || dt.minute > 59 ||
        dt.second < 0 || dt.second > 59) return false;

    if (!_rtc_dev && !init(_rtc_bus)) return false;

    // 2. 仅主动校时才恢复走时和 24 小时制，保留负载电容等设置
    uint8_t reg = 0, control = 0;
    auto err = i2c_master_transmit_receive(_rtc_dev, &reg, 1, &control, 1, kI2cTimeoutMs);
    if (err != ESP_OK) {
        TL_LOGE("RTC control read failed: %s", esp_err_to_name(err));
        return false;
    }
    if (control & tUnsupportedModes) {
        const uint8_t mode[] = {reg, static_cast<uint8_t>(control & ~tUnsupportedModes)};
        err = i2c_master_transmit(_rtc_dev, mode, sizeof(mode), kI2cTimeoutMs);
        if (err != ESP_OK) {
            TL_LOGE("RTC mode write failed: %s", esp_err_to_name(err));
            return false;
        }
    }

    // 3. 按寄存器顺序编码日期时间，并根据日期计算星期
    uint8_t buf[8] = {};
    buf[0] = kRegSeconds;
    buf[1] = decToBcd(static_cast<uint8_t>(dt.second)) & 0x7F;
    buf[2] = decToBcd(static_cast<uint8_t>(dt.minute));
    buf[3] = decToBcd(static_cast<uint8_t>(dt.hour));
    buf[4] = decToBcd(static_cast<uint8_t>(dt.day));
    buf[5] = static_cast<uint8_t>(computeWeekday(dt.year, dt.month, dt.day) & 0x07);
    buf[6] = decToBcd(static_cast<uint8_t>(dt.month));
    buf[7] = decToBcd(static_cast<uint8_t>(dt.year - 2000));

    // 4. 从秒寄存器开始一次写入日历数据
    err = i2c_master_transmit(_rtc_dev, buf, sizeof(buf), kI2cTimeoutMs);
    if (err != ESP_OK) {
        TL_LOGE("RTC write failed: %s", esp_err_to_name(err));
        return false;
    }
    TL_LOGI("RTC write successful");
    return true;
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

bool ClockService::ensureAttached() {
  return _rtc_dev || init(_rtc_bus);
}

bool ClockService::setupAlarmInput(gpio_isr_t handler, void *context) {
  // 1. U4 的 INT 为开漏低有效，先配置输入上拉
  gpio_config_t config{};
  config.pin_bit_mask = 1ULL << tAlarmPin;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = GPIO_PULLUP_ENABLE;
  config.intr_type = GPIO_INTR_NEGEDGE;
  auto result = gpio_config(&config);
  if (result != ESP_OK) {
    TL_LOGE("GPIO13 input failed: %s", esp_err_to_name(result));
    return false;
  }

  // 2. 触摸可能已经安装全局服务，只注册本引脚
  result = gpio_install_isr_service(0);
  if (result == ESP_OK || result == ESP_ERR_INVALID_STATE) {
    result = gpio_isr_handler_add(tAlarmPin, handler, context);
  }
  if (result != ESP_OK) {
    gpio_intr_disable(tAlarmPin);
    TL_LOGE("RTC ISR setup failed: %s", esp_err_to_name(result));
    return false;
  }
  TL_LOGI("RTC GPIO13 ready, level=%d", gpio_get_level(tAlarmPin));
  return true;
}

bool ClockService::alarmLineLow() const {
  return gpio_get_level(tAlarmPin) == 0;
}

bool ClockService::readControl(uint8_t &control) {
  const auto result = i2c_master_transmit_receive(_rtc_dev, &tControl2, 1, &control, 1, kI2cTimeoutMs);
  if (result != ESP_OK) {
    TL_LOGE("Read AF failed: %s", esp_err_to_name(result));
  }
  return result == ESP_OK;
}

bool ClockService::writeControl(uint8_t control) {
  // AF、TF 按写入值与原值相与。TF 写 1，避免误清刚发生的定时器事件。
  const uint8_t data[] = {tControl2, uint8_t(control | tTf)};
  const auto result = i2c_master_transmit(_rtc_dev, data, sizeof(data), kI2cTimeoutMs);
  if (result != ESP_OK) {
    TL_LOGE("Write AIE/AF failed: %s", esp_err_to_name(result));
  }
  return result == ESP_OK;
}

bool ClockService::isAlarmTriggered(bool &triggered) {
  uint8_t control = 0;
  if (!_rtc_dev || !readControl(control)) {
    return false;
  }
  triggered = control & tAf;
  return true;
}

bool ClockService::writeMatches(const DateTime *target) {
  // 1. AEN=1 忽略字段。使用 24 小时 BCD 的秒分时日，星期不参与比较
  uint8_t data[] = {tAlarmStart, tIgnore, tIgnore, tIgnore, tIgnore, tIgnore};
  if (target) {
    data[1] = decToBcd(target->second);
    data[2] = decToBcd(target->minute);
    data[3] = decToBcd(target->hour);
    data[4] = decToBcd(target->day);
  }

  // 2. 一次传输全部五个匹配寄存器
  const auto result = i2c_master_transmit(_rtc_dev, data, sizeof(data), kI2cTimeoutMs);
  if (result != ESP_OK) {
    TL_LOGE("Write RTC matches failed: %s", esp_err_to_name(result));
  }
  return result == ESP_OK;
}

bool ClockService::disableAlarm() {
  // 1. 先关闭输出并保留 AF，再停掉旧匹配，避免清除期间重新置位
  uint8_t control = 0;
  if (!_rtc_dev || !readControl(control) || !writeControl((control & ~tAie) | tAf) ||
      !writeMatches(nullptr)) {
    return false;
  }

  // 2. 清除 AF 并核实，不改变 MI、HMI、COF 和 TF
  if (!writeControl(control & ~(tAie | tAf)) || !readControl(control) || (control & (tAf | tAie))) {
    TL_LOGE("Clear AF or disable AIE failed");
    return false;
  }
  return true;
}

bool ClockService::setAlarm(const DateTime &target) {
  // 1. 只接受可表示的完整日历
  if (!target.valid || target.year < tMinYear || target.year > tMaxYear ||
      target.month < 1 || target.month > 12 || target.day < 1 ||
      target.day > daysInMonth(target.year, target.month) || target.hour < 0 ||
      target.hour > 23 || target.minute < 0 || target.minute > 59 ||
      target.second < 0 || target.second > 59) {
    return false;
  }

  // 2. 关闭旧闹钟、清标志、设置匹配，再打开 AIE。AF 写 1 保留刚到的匹配
  uint8_t control = 0;
  if (!disableAlarm() || !writeMatches(&target) || !readControl(control) ||
      !writeControl(control | tAie | tAf) || !readControl(control) || !(control & tAie)) {
    TL_LOGE("Arm RTC failed");
    return false;
  }
  return true;
}

}
