// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "power_service.hpp"

#include <algorithm>
#include "modules/log/log.hpp"
#include "esp_system.h"

namespace t_lucky {

namespace {
constexpr const char *tTag = "TL:Power";
constexpr uint8_t kAxp2101Addr = 0x34;
constexpr uint8_t kRegStatus1 = 0x00;
constexpr uint8_t kRegChipId = 0x03;
constexpr uint8_t kRegPmuConfig = 0x10;
constexpr uint8_t kRegPkeyTiming = 0x27;
constexpr uint8_t kRegIrqEnable1 = 0x41;
constexpr uint8_t kRegIrqStatus1 = 0x49;
constexpr uint8_t kSoftPowerOff = 1u << 0;
constexpr uint8_t kPkeyShort = 1u << 3;
constexpr uint8_t kPkeyLong = 1u << 2;
constexpr uint8_t kPkeyIrqs = kPkeyShort | kPkeyLong;
constexpr uint8_t kPkeyTimingMask = (3u << 4) | (3u << 2);
constexpr uint8_t kPkeyLong1500msOff6s = (1u << 4) | (1u << 2);
constexpr uint8_t kRegAdcCtrl = 0x30;
constexpr uint8_t kAdcVbatEnable = 1u << 0;
constexpr uint8_t kAdcTemperatureSenseEnable = 1u << 1;
constexpr uint8_t kAdcVbusEnable = 1u << 2;
constexpr uint8_t kAdcVsysEnable = 1u << 3;
constexpr uint8_t kRegVbatH = 0x34;
constexpr uint8_t kRegBatPercent = 0xA4;
constexpr int kI2cTimeoutMs = 100;
}

PowerService &PowerService::instance()
{
    static PowerService s_inst;
    return s_inst;
}

bool PowerService::regRead(uint8_t reg, uint8_t *buf, size_t len)
{
    if (!_pmu_dev) return false;
    return i2c_master_transmit_receive(_pmu_dev, &reg, 1, buf, len, kI2cTimeoutMs) == ESP_OK;
}

bool PowerService::regWrite(uint8_t reg, uint8_t val)
{
    if (!_pmu_dev) return false;
    uint8_t data[2] = {reg, val};
    return i2c_master_transmit(_pmu_dev, data, sizeof(data), kI2cTimeoutMs) == ESP_OK;
}

bool PowerService::init(i2c_master_bus_handle_t i2c_bus)
{
    // 1. 检查 PMU 初始化状态和共享 I²C 总线
    if (_pmu_dev) return _battery.pmu_present;
    if (i2c_bus == nullptr) {
        TL_LOGW("I2C bus NULL, AXP2101 battery monitoring disabled");
        return false;
    }

    // 2. 以 400 kHz 将 AXP2101 接入总线
    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = kAxp2101Addr;
    cfg.scl_speed_hz = 400000;

    if (i2c_master_bus_add_device(i2c_bus, &cfg, &_pmu_dev) != ESP_OK) {
        TL_LOGW("Failed to add AXP2101 I2C device");
        return false;
    }

    // 3. 读取芯片 ID，设备响应后配置电压采样
    uint8_t chip_id = 0;
    if (regRead(kRegChipId, &chip_id, 1)) {
        _battery.pmu_present = true;
        uint8_t adc = 0;
        if (regRead(kRegAdcCtrl, &adc, 1)) {
            adc |= kAdcVbatEnable | kAdcVbusEnable | kAdcVsysEnable;
            adc &= static_cast<uint8_t>(~kAdcTemperatureSenseEnable);
            regWrite(kRegAdcCtrl, adc);
        }

        // 4. 首次刷新电池状态，尝试启用电源键
        pollPmu();
        _power_key_ready = configurePowerKey();
        if (!_power_key_ready) {
            TL_LOGW("Unable to configure AXP2101 PWR key");
        }
        TL_LOGI("AXP2101 ready (chip=0x%02X, bat=%d%%, %umV, chg=%d)",
                 unsigned(chip_id), _battery.percent, unsigned(_battery.batt_mv), int(_battery.charging));
        return true;
    }

    // 5. 芯片未响应时移除设备并清空句柄
    i2c_master_bus_rm_device(_pmu_dev);
    _pmu_dev = nullptr;
    TL_LOGW("AXP2101 did not respond at 0x34");
    return false;
}

bool PowerService::configurePowerKey()
{
    // 1. 读取现有按键时序和中断使能位
    uint8_t timing = 0;
    uint8_t enable = 0;
    if (!regRead(kRegPkeyTiming, &timing, 1) || !regRead(kRegIrqEnable1, &enable, 1)) {
        return false;
    }

    // 2. 设置长按和关机时长，清除旧事件后启用短按与长按中断
    const uint8_t new_timing = (timing & ~kPkeyTimingMask) | kPkeyLong1500msOff6s;
    return (timing == new_timing || regWrite(kRegPkeyTiming, new_timing)) &&
           regWrite(kRegIrqStatus1, kPkeyIrqs) && regWrite(kRegIrqEnable1, enable | kPkeyIrqs);
}

ButtonPress PowerService::pollPowerKey()
{
    // 1. 读取电源键中断状态
    uint8_t status = 0;
    if (!_power_key_ready || !regRead(kRegIrqStatus1, &status, 1)) {
        return ButtonPress::NONE;
    }

    // 2. 筛出并清除本次按键事件
    const uint8_t pending = status & kPkeyIrqs;
    // AXP2101 REG 0x49 clears only the status bits written as 1.
    if (!pending || !regWrite(kRegIrqStatus1, pending)) {
        return ButtonPress::NONE;
    }

    // 3. 同时检测到两种事件时优先返回长按
    return pending & kPkeyLong ? ButtonPress::LONG : ButtonPress::SHORT;
}

bool PowerService::powerOff()
{
    uint8_t config = 0;
    return _battery.pmu_present && regRead(kRegPmuConfig, &config, 1) &&
           regWrite(kRegPmuConfig, config | kSoftPowerOff);
}

void PowerService::reboot()
{
    esp_restart();
}

void PowerService::pollPmu()
{
    // 1. 确认 PMU 在线并读取两个状态寄存器
    if (!_battery.pmu_present) {
        return;
    }
    uint8_t st[2] = {0, 0};
    if (!regRead(kRegStatus1, st, 2)) {
        return;
    }

    // 2. 解析并缓存外部供电、电池连接和充电状态
    const bool vbus_good = (st[0] & (1u << 5)) != 0;
    const bool bat_conn = (st[0] & (1u << 3)) != 0;
    const bool chg = ((st[1] >> 5) == 0x01);
    const bool vbus_in = ((st[1] & (1u << 3)) == 0) && vbus_good;

    _battery.battery_connected = bat_conn;
    _battery.vbus_in = vbus_in;
    _battery.charging = chg;

    // 3. 有电池时读取电量和电压，无电池时填入占位值
    if (bat_conn) {
        uint8_t pct = 0;
        if (regRead(kRegBatPercent, &pct, 1)) {
            _battery.percent = std::clamp<int>(pct, 0, 100);
        }
        uint8_t vraw[2] = {0, 0};
        if (regRead(kRegVbatH, vraw, 2)) {
            _battery.batt_mv = static_cast<uint16_t>(((vraw[0] & 0x1Fu) << 8) | vraw[1]);
        }
    } else {
        _battery.percent = 100;
        _battery.batt_mv = 0;
    }
}


}
