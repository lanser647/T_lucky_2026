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
};

enum class RecordStatus { Missing, Loaded, Invalid, Error };

// main 加载一次，之后只在 LVGL 上下文读写。update 只改 RAM，save 提交变化。
class StorageNvs {
public:
  static StorageNvs &instance();
  void load();
  Settings settings() const { return current_; }
  void update(Settings settings);
  void save();

  // 独立记录按键分配唯一写者，各次打开自己的 NVS 句柄，不接触 settings 和 LVGL。
  RecordStatus readRecord(const char *key, void *data, size_t size) const;
  bool writeRecord(const char *key, const void *data, size_t size) const;

private:
  StorageNvs() = default;

  Settings current_{};
  Settings saved_{};
  bool available_ = false;
  uint8_t retry_mask_ = 0;
  bool save_on_exit_only_ = false;
};

}
