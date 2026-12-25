#pragma once

#include "modules/power/power_policy.hpp"
#include "platform/imu/imu_input.hpp"

namespace t_lucky {

// 硬件任务独占 PMU 和 IMU。LVGL 只取快照和提交请求。
enum class ImuClient : uint8_t { About = 1 << 0, AutoRotate = 1 << 1 };
void sampleHardware(uint64_t now_ms);
BatteryStatus batterySnapshot();
void requestImu(bool visible, ImuClient client = ImuClient::About);
bool imuSnapshot(ImuSample &out);

enum class PowerStage { Idle, Closing, Saving, Muting, Ready, Cutting, Failed };
PowerStage powerStage();
bool requestPower(bool reboot, bool (*save_game)());
void advancePower();
void finishPowerOff();
const char *recoverPower();

}
