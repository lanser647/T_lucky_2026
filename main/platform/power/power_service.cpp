// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "power_service.hpp"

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
constexpr uint8_t kPkeyIrqs = kPkeyShort | kPkeyLong | (1u << 1); // 同时监听按下沿
constexpr uint8_t kPkeyTimingMask = 3u << 4;
constexpr uint8_t tPkeyLong1500ms = 1u << 4;
constexpr uint8_t kRegAdcCtrl = 0x30;
constexpr uint8_t kAdcVbatEnable = 1u << 0;
constexpr uint8_t tGaugeControl = 0x18;
constexpr uint8_t tBatteryIrq = 0x48;
constexpr uint8_t tProtectionIrq = 0x4A;
constexpr uint8_t tDetection = 0x68;
constexpr uint8_t kRegVbatH = 0x34;
constexpr uint8_t kRegBatPercent = 0xA4;
constexpr int kI2cTimeoutMs = 12;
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
    if (regRead(kRegChipId, &chip_id, 1) && chip_id == 0x4A) {
        _battery.pmu_present = true;
        // 仅补开 VBAT，保留 TS、温度保护及全部充电设置。
        uint8_t adc = 0;
        if (!regRead(kRegAdcCtrl, &adc, 1) ||
            (!(adc & kAdcVbatEnable) && !regWrite(kRegAdcCtrl, adc | kAdcVbatEnable))) {
            TL_LOGW("VBAT ADC unavailable");
        }

        // 4. 首次刷新电池状态，尝试启用电源键
        pollPmu();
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
    TL_LOGW("AXP2101 not verified, ID=0x%02X", unsigned(chip_id));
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

    // 2. 只设置 IRQLEVEL，保留硬件关机时长，清除旧事件后启用短按与长按中断
    const uint8_t new_timing = (timing & ~kPkeyTimingMask) | tPkeyLong1500ms;
    return (timing == new_timing || regWrite(kRegPkeyTiming, new_timing)) &&
           regWrite(kRegIrqStatus1, kPkeyIrqs) && regWrite(kRegIrqEnable1, enable | kPkeyIrqs);
}

ButtonPress PowerService::pollPowerKey(bool discard)
{
    // 1. 读取电源键中断状态
    uint8_t status = 0;
    if (discard) _key_armed = false;
    if (!_power_key_ready || !regRead(kRegIrqStatus1, &status, 1)) {
        _key_armed = false;
        return ButtonPress::NONE;
    }

    // 2. 筛出并清除本次按键事件
    const uint8_t pending = status & kPkeyIrqs;
    // AXP2101 REG 0x49 clears only the status bits written as 1.
    if (!pending) return ButtonPress::NONE;
    if (!regWrite(kRegIrqStatus1, pending) || discard) {
        _key_armed = false;
        return ButtonPress::NONE;
    }

    // 3. 只接收本轮按下沿后的首个短按或长按，长按优先
    if (pending & (1u << 1)) _key_armed = true;
    if (!_key_armed || !(pending & (kPkeyShort | kPkeyLong))) return ButtonPress::NONE;
    _key_armed = false;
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
    // 1. 每轮从未知状态开始，通信失败不沿用上次百分比
    if (!_battery.pmu_present) return;
    _battery = {};
    _battery.pmu_present = true;
    if (!_power_key_ready) {
        _power_key_ready = configurePowerKey();
        if (_power_key_ready) TL_LOGI("PWR key ready");
    }
    uint8_t st[2]{}, detection = 0;
    if (!regRead(kRegStatus1, st, 2) || !regRead(tDetection, &detection, 1) || !(detection & 1)) return;

    // 2. 区分 VBUS good、输入限压、热调节和充电完成
    _battery.valid = true;
    _battery.battery_connected = st[0] & 0x08;
    // 温度和电源故障是锁存记录，保守限制高亮，不清其它模块的保护事件。
    uint8_t thermal = 0, fault = 0;
    _battery.limited = (st[0] & 0x03) || (st[1] & 0x08) ||
        !regRead(tBatteryIrq, &thermal, 1) || (thermal & 0x0F) ||
        !regRead(tProtectionIrq, &fault, 1) || (fault & 0x47);
    _battery.vbus_in = (st[0] & 0x20) && !(st[1] & 0x08);
    if (!_battery.battery_connected) return;
    _battery.full = _battery.vbus_in && (st[1] & 7) == 4;
    _battery.charging = _battery.vbus_in && !_battery.full && (st[1] & 0x60) == 0x20;

    // 3. 电量计和电压各自判断可用性。高六位在先，每 LSB 为 1 mV。
    uint8_t gauge = 0, pct = 0, adc = 0, raw[2]{};
    if (regRead(tGaugeControl, &gauge, 1) && (gauge & 8) &&
        regRead(kRegBatPercent, &pct, 1) && pct <= 100) {
        _battery.percent = pct;
    }
    if (regRead(kRegAdcCtrl, &adc, 1) && (adc & kAdcVbatEnable) && regRead(kRegVbatH, raw, 2)) {
        const unsigned mv = ((raw[0] & 0x3Fu) << 8) | raw[1];
        if (mv && mv <= 5000) _battery.batt_mv = mv;
    }
}

}
