#pragma once

#include <cstddef>
#include <cstdint>

namespace t_lucky {

struct Settings {
  uint32_t merit = 0;
  uint32_t countdown_s = 300;
  uint8_t focus_minutes = 25;
  uint8_t fish_mode = 0;
  bool sound_enabled = true;
  uint8_t brightness = 30;
  uint8_t volume = 30;
  bool keep_awake = true;
  uint16_t timeout_s = 60;
  uint8_t shore_bay = 0;
  uint8_t shore_theme = 0;
  bool shore_panorama = true;
  bool boot_blessing = true;
  uint8_t ui_theme = 0;        // 0=粉(默认), 1=荒
  bool rotation_locked = true;
  uint8_t screen_rotation = 0; // 0..3 -> 0°/90°/180°/270°
  uint8_t study_item = 0;      // 0..15 番茄钟当前学习项
  uint8_t pomodoro_mode = 0;   // 0=倒计时, 1=正计时
};

constexpr uint16_t tScreenTimeouts[] = {15, 30, 60, 180, 300, 600, 0};

inline Settings validated(Settings settings) {
  if (settings.shore_bay > 2) settings.shore_bay = 0;
  if (settings.shore_theme > 2) settings.shore_theme = 0;
  if (settings.ui_theme > 1) settings.ui_theme = 0;
  if (settings.screen_rotation > 3) settings.screen_rotation = 0;
  if (settings.study_item > 15) settings.study_item = 0;
  if (settings.pomodoro_mode > 1) settings.pomodoro_mode = 0;
  if (settings.brightness < 10 || settings.brightness > 100) settings.brightness = 30;
  if (settings.volume > 100) settings.volume = 30;
  for (auto seconds : tScreenTimeouts) {
    if (settings.timeout_s == seconds) return settings;
  }
  settings.timeout_s = 60;
  return settings;
}

enum class RecordStatus { Missing, Loaded, Invalid, Error };

// main 加载一次，LVGL 持有当前值。关机时硬件任务只提交冻结副本。
class StorageNvs {
public:
  static StorageNvs &instance();
  void load();
  Settings settings() const { return current_; }
  void update(Settings settings);
  void save();
  // 关机时 LVGL 暂停提交，硬件任务只写副本，恢复时由 LVGL 收回结果。
  void freeze();
  bool flushFrozen();
  void thaw();

  // 独立记录按键分配唯一写者，各次打开自己的 NVS 句柄，不接触 settings 和 LVGL。
  RecordStatus readRecord(const char *key, void *data, size_t size) const;
  bool writeRecord(const char *key, const void *data, size_t size) const;

private:
  StorageNvs() = default;

  Settings current_{};
  Settings saved_{};
  Settings frozen_{};
  uint32_t frozen_mask_ = 0;
  bool frozen_ok_ = false;
  bool paused_ = false;
  uint32_t pendingMask() const;
  bool commit(const Settings &values, uint32_t pending) const;
  bool available_ = false;
  uint32_t retry_mask_ = 0;
  bool save_on_exit_only_ = false;
};

}
