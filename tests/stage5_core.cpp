// 主机端纯逻辑测试，运行命令见 4747/stage5/test-checklist.md。
#include <cassert>
#include <cstdio>

#include "modules/button/button_event.hpp"
#include "modules/display/screen_manager.hpp"
#include "modules/power/power_policy.hpp"

using namespace t_lucky;

void checkKeys() {
  ButtonLogic key;
  using Press = ButtonPress;
  assert(key.update(true, 0) == Press::NONE);
  assert(key.update(false, 20) == Press::NONE);
  assert(key.update(true, 40) == Press::NONE);
  assert(key.update(true, 65) == Press::NONE);
  assert(key.update(false, 100) == Press::NONE);
  assert(key.update(false, 124) == Press::NONE);
  assert(key.update(false, 125) == Press::SHORT);
  key.update(true, 200);
  key.update(true, 230);
  assert(key.update(true, 1699) == Press::NONE);
  assert(key.update(true, 1700) == Press::LONG);
  assert(key.update(true, 1900) == Press::NONE);
  assert(key.update(false, 1910) == Press::NONE);
  assert(key.update(false, 1980) == Press::NONE);
  key.update(true, 2100);
  key.update(true, 2140);
  key.waitRelease();
  assert(key.update(true, 4000) == Press::NONE);
  key.update(false, 4020);
  assert(key.update(false, 4060) == Press::NONE);
  key.update(true, 4100);
  key.update(true, 4140);
  key.update(false, 5599);
  assert(key.update(false, 5650) == Press::SHORT);
  using Target = ButtonTarget;
  assert(buttonTarget(true, true, true, true, true) == Target::Blocked);
  assert(buttonTarget(false, true, true, true, true) == Target::Reminder);
  assert(buttonTarget(false, false, true, true, true) == Target::Flashlight);
  assert(buttonTarget(false, false, false, true, true) == Target::Menu);
  assert(buttonTarget(false, false, false, false, true) == Target::Wake);
  assert(buttonTarget(false, false, false, false, false) == Target::Page);
}

void checkScreen() {
  using State = ScreenState;
  Settings settings;
  settings.keep_awake = true;
  settings.brightness = 47;
  assert(idleState(State::Active, settings, 49999, false, false, 0, true) == State::Active);
  assert(idleState(State::Active, settings, 50000, false, false, 0, true) == State::Dimmed);
  assert(idleState(State::Dimmed, settings, 0, false, false, 0, true) == State::Active);
  assert(idleState(State::Dimmed, settings, 60000, false, false, 0, true) == State::ScreenOff);
  assert(idleState(State::Active, settings, 60000, true, false, 0, true) == State::Active);
  assert(idleState(State::ScreenOff, settings, 60000, true, true, 0, true) == State::ScreenOff);
  assert(idleState(State::Flashlight, settings, 0, true, true, 299999, true) == State::Flashlight);
  assert(idleState(State::Flashlight, settings, 0, true, true, 300000, true) == State::Active);
  assert(idleState(State::Flashlight, settings, 0, true, true, 1, false) == State::Active);
  assert(screenBrightness(State::Flashlight, settings) == 100);
  assert(screenBrightness(State::ScreenOff, settings) == 0);
  assert(screenBrightness(State::Dimmed, settings) == 10);
  assert(screenBrightness(State::Active, settings) == 47);
  for (auto seconds : tScreenTimeouts) {
    settings.timeout_s = seconds;
    assert(validated(settings).timeout_s == seconds);
  }
  assert(idleState(State::Active, settings, UINT32_MAX, false, false, 0, true) == State::Active);
  settings.timeout_s = 16;
  settings.volume = 101;
  settings.brightness = 9;
  const auto defaults = validated(settings);
  assert(defaults.timeout_s == 60 && defaults.volume == 30 && defaults.brightness == 30);
  settings.volume = 0;
  settings.brightness = 100;
  assert(validated(settings).volume == 0 && validated(settings).brightness == 100);
}

void checkBattery() {
  BatteryStatus b;
  b.percent = 100;
  assert(batteryIcon(b) == BatteryIcon::Unknown && canIlluminate(b));
  b.valid = b.vbus_in = true;
  assert(batteryIcon(b) == BatteryIcon::Usb && canIlluminate(b));
  b.battery_connected = true;
  b.batt_mv = 3800;
  assert(batteryIcon(b) == BatteryIcon::Normal && canIlluminate(b));
  b.percent = 29;
  assert(batteryIcon(b) == BatteryIcon::Low);
  b.percent = 14;
  assert(batteryIcon(b) == BatteryIcon::Critical && canIlluminate(b));
  b.charging = true;
  assert(batteryIcon(b) == BatteryIcon::Charging);
  b.percent = 255;
  assert(batteryIcon(b) == BatteryIcon::Unknown);
  b.percent = 30;
  b.limited = true;
  assert(canIlluminate(b));
}

int main() {
  checkKeys();
  checkScreen();
  checkBattery();
  std::puts("Stage 5 core passed");
}
