#include "modules/storage/storage_nvs.hpp"

#include "lvgl.h"
#include "modules/log/log.hpp"
#include "nvs.h"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Storage";
constexpr const char *tNamespace = "t_lucky";
constexpr uint32_t tSavePeriodMs = 15000;
constexpr uint8_t tMerit = 1 << 0;
constexpr uint8_t tFocus = 1 << 1;
constexpr uint8_t tMode = 1 << 2;
constexpr uint8_t tCountdown = 1 << 4;
constexpr uint8_t tSound = 1 << 3;
lv_timer_t *save_timer = nullptr;

void onSaveTimer(lv_timer_t *) {
  StorageNvs::instance().save();
}

bool readSettings(nvs_handle_t handle, Settings &settings) {
  // 1. 缺项沿用默认值。其他读错不允许把默认值覆盖回原配置。
  const auto read = [](const char *key, esp_err_t result) {
    if (result == ESP_OK || result == ESP_ERR_NVS_NOT_FOUND) {
      return true;
    }
    TL_LOGW("Read %s failed: %s", key, esp_err_to_name(result));
    return false;
  };
  uint8_t enabled = 1;
  if (!read("merit", nvs_get_u32(handle, "merit", &settings.merit)) ||
      !read("focus", nvs_get_u8(handle, "focus", &settings.focus_minutes)) ||
      !read("mode", nvs_get_u8(handle, "mode", &settings.fish_mode)) ||
      !read("sound", nvs_get_u8(handle, "sound", &enabled))) {
    return false;
  }

  // 2. 非法配置只在 RAM 恢复默认值
  if (!read("countdown", nvs_get_u32(handle, "countdown", &settings.countdown_s)) ||
      !settings.countdown_s || settings.countdown_s >= 86400) {
    TL_LOGW("Invalid countdown duration, using default");
    settings.countdown_s = Settings{}.countdown_s;
  }
  if (settings.focus_minutes < 5 || settings.focus_minutes > 60 || settings.focus_minutes % 5) {
    TL_LOGW("Invalid focus duration, using default");
    settings.focus_minutes = Settings{}.focus_minutes;
  }
  if (settings.fish_mode >= 4) {
    TL_LOGW("Invalid fish mode, using default");
    settings.fish_mode = 0;
  }
  if (enabled > 1) {
    TL_LOGW("Invalid sound preference, enabling feedback");
  }
  settings.sound_enabled = enabled != 0;
  return true;
}

}

StorageNvs &StorageNvs::instance() {
  static StorageNvs storage;
  return storage;
}

void StorageNvs::load() {
  // 1. 借用 services_init 已初始化的 NVS，首次启动不创建命名空间
  nvs_handle_t handle{};
  const auto result = nvs_open(tNamespace, NVS_READONLY, &handle);
  if (result == ESP_ERR_NVS_NOT_FOUND) {
    available_ = true;
    TL_LOGI("Using defaults, merit=0");
    return;
  }
  if (result != ESP_OK) {
    TL_LOGW("Open settings failed: %s, RAM only", esp_err_to_name(result));
    return;
  }

  // 2. 读取成功后才发布快照，句柄不跨调用保留
  Settings settings;
  available_ = readSettings(handle, settings);
  nvs_close(handle);
  if (!available_) {
    TL_LOGW("Settings unavailable, RAM only");
    return;
  }
  current_ = saved_ = settings;
  TL_LOGI("Loaded focus=%u merit=%lu sound=%d mode=%u", unsigned(settings.focus_minutes),
          static_cast<unsigned long>(settings.merit), settings.sound_enabled, unsigned(settings.fish_mode));
}

void StorageNvs::update(Settings settings) {
  // 1. 连敲只更新值，不能反复重置保存期限
  current_ = settings;
  if (!available_ || save_timer || save_on_exit_only_) {
    return;
  }

  // 2. 首次变更后合并写入，退出页面还会主动提交
  save_timer = lv_timer_create(onSaveTimer, tSavePeriodMs, nullptr);
  if (!save_timer) {
    // 本页连敲不再反复申请和告警，退出保存后下次变化可重试。
    save_on_exit_only_ = true;
    TL_LOGW("Save timer unavailable, waiting for page exit");
  }
}

void StorageNvs::save() {
  // 1. 与上次成功提交的值比较，改回原值也无需写入
  save_on_exit_only_ = false;
  uint8_t pending = retry_mask_;
  if (current_.countdown_s != saved_.countdown_s) {
    pending |= tCountdown;
  }
  if (current_.merit != saved_.merit) {
    pending |= tMerit;
  }
  if (current_.focus_minutes != saved_.focus_minutes) {
    pending |= tFocus;
  }
  if (current_.fish_mode != saved_.fish_mode) {
    pending |= tMode;
  }
  if (current_.sound_enabled != saved_.sound_enabled) {
    pending |= tSound;
  }
  if (available_ && pending) {
    // 2. 失败时可能已部分写入，重试需覆盖受影响的键，即使用户已改回原值
    nvs_handle_t handle{};
    auto result = nvs_open(tNamespace, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
      if (pending & tMerit) {
        result = nvs_set_u32(handle, "merit", current_.merit);
      }
      if (result == ESP_OK && (pending & tFocus)) {
        result = nvs_set_u8(handle, "focus", current_.focus_minutes);
      }
      if (result == ESP_OK && (pending & tMode)) {
        result = nvs_set_u8(handle, "mode", current_.fish_mode);
      }
      if (result == ESP_OK && (pending & tSound)) {
        result = nvs_set_u8(handle, "sound", current_.sound_enabled);
      }
      if (result == ESP_OK && (pending & tCountdown)) {
        result = nvs_set_u32(handle, "countdown", current_.countdown_s);
      }
      if (result == ESP_OK) {
        result = nvs_commit(handle);
      }
      nvs_close(handle);
    }

    // 3. 提交失败保留待保存状态，限频告警，下一周期重试
    if (result != ESP_OK) {
      if (!retry_mask_) {
        TL_LOGW("Save failed: %s, keeping RAM changes", esp_err_to_name(result));
      }
      retry_mask_ = pending;
      return;
    }
    saved_ = current_;
    retry_mask_ = 0;
    TL_LOGI("Saved focus=%u merit=%lu sound=%d mode=%u", unsigned(saved_.focus_minutes),
            static_cast<unsigned long>(saved_.merit), saved_.sound_enabled, unsigned(saved_.fish_mode));
  }

  // 4. 没有待写数据后销毁定时器
  if (save_timer) {
    lv_timer_delete(save_timer);
    save_timer = nullptr;
  }
}

RecordStatus StorageNvs::readRecord(const char *key, void *data, size_t size) const {
  // 1. 区分空记录、长度不符和实际读取故障
  nvs_handle_t handle{};
  size_t length = size;
  auto result = nvs_open(tNamespace, NVS_READONLY, &handle);
  if (result == ESP_OK) {
    result = nvs_get_blob(handle, key, data, &length);
    nvs_close(handle);
  }
  if (result == ESP_ERR_NVS_NOT_FOUND) {
    return RecordStatus::Missing;
  }

  // 2. 读故障时调用方禁止用默认值覆盖原记录
  if (result == ESP_ERR_NVS_INVALID_LENGTH || (result == ESP_OK && length != size)) {
    TL_LOGW("Unexpected %s record length", key);
    return RecordStatus::Invalid;
  }
  if (result != ESP_OK) {
    TL_LOGE("Read %s failed: %s", key, esp_err_to_name(result));
    return RecordStatus::Error;
  }
  return RecordStatus::Loaded;
}

bool StorageNvs::writeRecord(const char *key, const void *data, size_t size) const {
  // 1. 整份快照提交，每个键只有一个写者
  nvs_handle_t handle{};
  auto result = nvs_open(tNamespace, NVS_READWRITE, &handle);
  if (result == ESP_OK) {
    result = nvs_set_blob(handle, key, data, size);
    if (result == ESP_OK) {
      result = nvs_commit(handle);
    }
    nvs_close(handle);
  }

  // 2. 失败由记录所有者保留最新值重试
  if (result != ESP_OK) {
    TL_LOGE("Save %s failed: %s", key, esp_err_to_name(result));
  }
  return result == ESP_OK;
}

}
