#include "modules/storage/storage_nvs.hpp"

#include "lvgl.h"
#include "modules/log/log.hpp"
#include "nvs.h"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Storage";
constexpr const char *tNamespace = "t_lucky";
constexpr uint32_t tSavePeriodMs = 15000;
constexpr uint32_t tMerit = 1U << 0;
constexpr uint32_t tFocus = 1U << 1;
constexpr uint32_t tMode = 1U << 2;
constexpr uint32_t tSound = 1U << 3;
constexpr uint32_t tCountdown = 1U << 4;
constexpr uint32_t tBrightness = 1U << 5;
constexpr uint32_t tVolume = 1U << 6;
constexpr uint32_t tTimeout = 1U << 7;
constexpr uint32_t tAwake = 1U << 8;
constexpr uint32_t tShoreBay = 1U << 9;
constexpr uint32_t tShoreTheme = 1U << 10;
constexpr uint32_t tShoreView = 1U << 11;
constexpr uint32_t tBootBlessing = 1U << 12;
constexpr uint32_t tUiTheme = 1U << 13;
constexpr uint32_t tRotLock = 1U << 14;
constexpr uint32_t tRotDir = 1U << 15;
constexpr uint32_t tStudyItem = 1U << 16;
constexpr uint32_t tPomoMode = 1U << 17;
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
  // 3. 新字段独立读取，缺项或读错不影响其它旧配置
  uint8_t awake = 1;
  if (!read("bright", nvs_get_u8(handle, "bright", &settings.brightness))) settings.brightness = 30;
  if (!read("volume", nvs_get_u8(handle, "volume", &settings.volume))) settings.volume = 30;
  if (!read("screen_s", nvs_get_u16(handle, "screen_s", &settings.timeout_s))) settings.timeout_s = 60;
  settings.keep_awake = !read("usb_on", nvs_get_u8(handle, "usb_on", &awake)) || awake != 0;
  uint8_t panorama = 1;
  if (!read("shore_bay", nvs_get_u8(handle, "shore_bay", &settings.shore_bay))) settings.shore_bay = 0;
  if (!read("shore_theme", nvs_get_u8(handle, "shore_theme", &settings.shore_theme))) settings.shore_theme = 0;
  settings.shore_panorama = !read("shore_view", nvs_get_u8(handle, "shore_view", &panorama)) || panorama != 0;
  uint8_t blessing = 1;
  settings.boot_blessing = !read("blessing", nvs_get_u8(handle, "blessing", &blessing)) || blessing != 0;
  if (!read("ui_theme", nvs_get_u8(handle, "ui_theme", &settings.ui_theme))) settings.ui_theme = 0;
  uint8_t rot_lock = 1;
  settings.rotation_locked = !read("rot_lock", nvs_get_u8(handle, "rot_lock", &rot_lock)) || rot_lock != 0;
  if (!read("rot_dir", nvs_get_u8(handle, "rot_dir", &settings.screen_rotation))) settings.screen_rotation = 0;
  if (!read("study_id", nvs_get_u8(handle, "study_id", &settings.study_item))) settings.study_item = 0;
  if (!read("pomo_mode", nvs_get_u8(handle, "pomo_mode", &settings.pomodoro_mode))) settings.pomodoro_mode = 0;
  settings = validated(settings);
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
  current_ = validated(settings);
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

uint32_t StorageNvs::pendingMask() const {
  uint32_t pending = retry_mask_;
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
  if (current_.brightness != saved_.brightness) pending |= tBrightness;
  if (current_.volume != saved_.volume) pending |= tVolume;
  if (current_.timeout_s != saved_.timeout_s) pending |= tTimeout;
  if (current_.keep_awake != saved_.keep_awake) pending |= tAwake;
  if (current_.shore_bay != saved_.shore_bay) pending |= tShoreBay;
  if (current_.shore_theme != saved_.shore_theme) pending |= tShoreTheme;
  if (current_.shore_panorama != saved_.shore_panorama) pending |= tShoreView;
  if (current_.boot_blessing != saved_.boot_blessing) pending |= tBootBlessing;
  if (current_.ui_theme != saved_.ui_theme) pending |= tUiTheme;
  if (current_.rotation_locked != saved_.rotation_locked) pending |= tRotLock;
  if (current_.screen_rotation != saved_.screen_rotation) pending |= tRotDir;
  if (current_.study_item != saved_.study_item) pending |= tStudyItem;
  if (current_.pomodoro_mode != saved_.pomodoro_mode) pending |= tPomoMode;
  return pending;
}

bool StorageNvs::commit(const Settings &values, uint32_t pending) const {
  if (!pending) return true;
  if (!available_) return false;

  // 1. 只写有变化的字段，失败时整组保留重试
  nvs_handle_t handle{};
  auto result = nvs_open(tNamespace, NVS_READWRITE, &handle);
  if (result == ESP_OK) {
    if (pending & tMerit) {
      result = nvs_set_u32(handle, "merit", values.merit);
    }
    if (result == ESP_OK && (pending & tFocus)) {
      result = nvs_set_u8(handle, "focus", values.focus_minutes);
    }
    if (result == ESP_OK && (pending & tMode)) {
      result = nvs_set_u8(handle, "mode", values.fish_mode);
    }
    if (result == ESP_OK && (pending & tSound)) {
      result = nvs_set_u8(handle, "sound", values.sound_enabled);
    }
    if (result == ESP_OK && (pending & tCountdown)) {
      result = nvs_set_u32(handle, "countdown", values.countdown_s);
    }
    if (result == ESP_OK && (pending & tBrightness)) result = nvs_set_u8(handle, "bright", values.brightness);
    if (result == ESP_OK && (pending & tVolume)) result = nvs_set_u8(handle, "volume", values.volume);
    if (result == ESP_OK && (pending & tTimeout)) result = nvs_set_u16(handle, "screen_s", values.timeout_s);
    if (result == ESP_OK && (pending & tAwake)) result = nvs_set_u8(handle, "usb_on", values.keep_awake);
    if (result == ESP_OK && (pending & tShoreBay)) result = nvs_set_u8(handle, "shore_bay", values.shore_bay);
    if (result == ESP_OK && (pending & tShoreTheme)) result = nvs_set_u8(handle, "shore_theme", values.shore_theme);
    if (result == ESP_OK && (pending & tShoreView)) result = nvs_set_u8(handle, "shore_view", values.shore_panorama);
    if (result == ESP_OK && (pending & tBootBlessing)) result = nvs_set_u8(handle, "blessing", values.boot_blessing);
    if (result == ESP_OK && (pending & tUiTheme)) result = nvs_set_u8(handle, "ui_theme", values.ui_theme);
    if (result == ESP_OK && (pending & tRotLock)) result = nvs_set_u8(handle, "rot_lock", values.rotation_locked);
    if (result == ESP_OK && (pending & tRotDir)) result = nvs_set_u8(handle, "rot_dir", values.screen_rotation);
    if (result == ESP_OK && (pending & tStudyItem)) result = nvs_set_u8(handle, "study_id", values.study_item);
    if (result == ESP_OK && (pending & tPomoMode)) result = nvs_set_u8(handle, "pomo_mode", values.pomodoro_mode);

    // 2. 一次提交并关闭句柄
    if (result == ESP_OK) {
      result = nvs_commit(handle);
    }
    nvs_close(handle);
  }

  if (result != ESP_OK) TL_LOGW("Save failed: %s", esp_err_to_name(result));
  return result == ESP_OK;
}

void StorageNvs::freeze() {
  paused_ = true;
  frozen_ = current_;
  frozen_mask_ = pendingMask();
  frozen_ok_ = false;
}

bool StorageNvs::flushFrozen() {
  frozen_ok_ = commit(frozen_, frozen_mask_);
  return frozen_ok_;
}

void StorageNvs::thaw() {
  paused_ = false;
  if (frozen_ok_) saved_ = frozen_;
  retry_mask_ = frozen_ok_ ? 0 : frozen_mask_;
  if (pendingMask()) update(current_);
}

void StorageNvs::save() {
  // 1. 关机交接期间不重复写 Flash
  if (paused_) return;
  save_on_exit_only_ = false;
  const auto pending = pendingMask();
  if (pending) {
    // 2. 部分写入后，即使用户改回原值也要覆盖这些键
    if (!commit(current_, pending)) {
      retry_mask_ = pending;
      return;
    }
    saved_ = current_;
    retry_mask_ = 0;
    TL_LOGI("Saved focus=%u merit=%lu sound=%d mode=%u", unsigned(saved_.focus_minutes),
            static_cast<unsigned long>(saved_.merit), saved_.sound_enabled, unsigned(saved_.fish_mode));
  }

  // 3. 没有待写数据后销毁定时器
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
