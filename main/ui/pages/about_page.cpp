#include "ui/pages/about_page.hpp"

#include <cstdio>
#include "esp_timer.h"
#include "modules/audio/sound_service.hpp"
#include "modules/hardware/hardware.hpp"
#include "modules/log/log.hpp"
#include "modules/power/power_manager.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/system_controls.hpp"
#include "ui/toast.hpp"

namespace t_lucky {
namespace {
constexpr const char *tTag = "TL:About";
constexpr const char *tVersion = "Version 1.0.0 · 持续更新中...";
constexpr uint32_t tSecretTapWindowMs = 600;
constexpr uint8_t tSecretTapCount = 5;
struct AboutView {
  lv_timer_t *timer;
  lv_obj_t *uptime;
  lv_obj_t *power[4];
  lv_obj_t *sensor;
  lv_obj_t *axes[3];
  lv_obj_t *temperature;
  uint32_t last_tap_ms;
  uint8_t tap_count;
};
AboutView view{};

void onDeleted(lv_event_t *) {
  requestImu(false);
  if (view.timer) lv_timer_delete(view.timer);
  view = {};
}

lv_obj_t *line(lv_obj_t *card, const char *text, int y, uint32_t color) {
  auto *label = createLabel(card, text, &ui_zh_20, color);
  if (label) lv_obj_align(label, LV_ALIGN_LEFT_MID, 22, y);
  return label;
}

lv_obj_t *line(lv_obj_t *card, const char *text, int y) {
  return line(card, text, y, currentTheme().text);
}

void refreshStatus() {
  // 1. 系统运行时间随单调时钟递增
  const auto info = deviceInfo();
  const unsigned seconds = esp_timer_get_time() / 1000000;
  char text[96];
  std::snprintf(text, sizeof(text), "运行时间   %02u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
  setLabelText(view.uptime, text);

  // 2. 仅使用快照，缺失电量、无电池和芯片无响应分别处理
  const auto b = batterySnapshot();
  const char *pmu = b.valid ? "已连接" : "不可用";
  std::snprintf(text, sizeof(text), "AXP2101  %s   USB  %s", pmu,
                !b.valid ? "--" : b.vbus_in ? "供电" : "无有效供电");
  setLabelText(view.power[0], text);
  char percent[16] = "--%";
  char voltage[20] = "--";
  if (b.valid && b.battery_connected) {
    if (b.percent >= 0) std::snprintf(percent, sizeof(percent), "%d%%", b.percent);
    if (b.batt_mv) std::snprintf(voltage, sizeof(voltage), "%u mV", unsigned(b.batt_mv));
  }
  std::snprintf(text, sizeof(text), "电池   %s     电压   %s", b.valid && !b.battery_connected ? "未安装" : percent, voltage);
  setLabelText(view.power[1], text);
  const char *charge = !b.valid || !b.battery_connected ? "--" :
                       b.full ? "已充满" : b.charging ? "充电中" : "未充电";
  std::snprintf(text, sizeof(text), "充电状态  %s   RTC  %s", charge, info.rtc_valid ? "上次有效" : "未就绪");
  setLabelText(view.power[2], text);
  setLabelText(view.power[3], SoundService::instance().isReady() ? "音频输出   已初始化" : "音频输出   不可用");
}

void onRefresh(lv_timer_t *) {
  // 1. 滚到六轴区域才请求测量。整页被覆盖时也要停止。
  const bool visible = pageVisible();
  const bool axes = visible && lv_obj_is_visible(view.sensor);
  requestImu(axes);
  if (!visible) return;
  refreshStatus();
  if (!axes) return;

  // 2. 只显示近期完整样本
  ImuSample sample{};
  const bool valid = imuSnapshot(sample);
  const float accel[] = {sample.accel_x, sample.accel_y, sample.accel_z};
  const float gyro[] = {sample.gyro_x, sample.gyro_y, sample.gyro_z};
  char text[80];
  for (int i = 0; i < 3; ++i) {
    if (valid) std::snprintf(text, sizeof(text), "%c    %.2f m/s²       %.2f °/s", 'X' + i, accel[i], gyro[i]);
    else std::snprintf(text, sizeof(text), "%c    -- m/s²       -- °/s", 'X' + i);
    setLabelText(view.axes[i], text);
  }
  if (valid) std::snprintf(text, sizeof(text), "芯片温度   %.1f ℃", sample.temperature);
  setLabelText(view.temperature, valid ? text : "芯片温度   --  ·  暂无数据");
}

void onScrollBegin(lv_event_t *) {
  view.tap_count = 0;
}

void onIdentityClicked(lv_event_t *event) {
  // 1. 拖动列表或超出 600 ms 间隔时重新计数
  auto *list = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
  if (list && lv_obj_is_scrolling(list)) {
    view.tap_count = 0;
    return;
  }
  const uint32_t now_ms = lv_tick_get();
  if (view.tap_count > 0 && lv_tick_elaps(view.last_tap_ms) > tSecretTapWindowMs) {
    view.tap_count = 0;
  }
  view.last_tap_ms = now_ms;
  if (++view.tap_count < tSecretTapCount) {
    return;
  }

  // 2. 连点 5 次切换开机祝福开关，立即落盘并弹出轻提示
  view.tap_count = 0;
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.boot_blessing = !settings.boot_blessing;
  storage.update(settings);
  storage.save();
  SoundService::instance().play(SoundEffect::Click);
  Toast::show(settings.boot_blessing ? "二级页面已开启" : "二级页面已关闭");
  TL_LOGI("Boot blessing toggled: %d", settings.boot_blessing);
}

bool createIdentity(lv_obj_t *list) {
  const auto &theme = currentTheme();
  auto *card = createCard(list, 2, 144);
  if (!card) return false;
  auto *name = createLabel(card, "T_lucky", &lv_font_montserrat_28, theme.text);
  auto *gift = createLabel(card, "For 全世界最好的静静~", &ui_zh_20, theme.accent_soft);
  auto *version = createLabel(card, tVersion, &ui_zh_20, theme.text_muted);
  if (!name || !gift || !version) return false;
  lv_obj_align(name, LV_ALIGN_CENTER, 0, -40);
  lv_obj_center(gift);
  lv_obj_align(version, LV_ALIGN_CENTER, 0, 39);
  return lv_obj_add_event_cb(card, onIdentityClicked, LV_EVENT_SHORT_CLICKED, list) != nullptr;
}

bool createDevice(lv_obj_t *list) {
  auto *card = createCard(list, 158, 216);
  if (!card || !line(card, "设备信息", -79, currentTheme().accent_soft) ||
      !line(card, "ESP32-S3  ·  2.16英寸 AMOLED", -38) ||
      !line(card, "分辨率   480×480", 0)) return false;
  const auto info = deviceInfo();
  auto *memory = line(card, "", 38);
  view.uptime = line(card, "", 76);
  if (!memory || !view.uptime) return false;
  char flash[20] = "--", psram[20] = "--";
  if (info.flash_mb) std::snprintf(flash, sizeof(flash), "%u MB", info.flash_mb);
  if (info.psram_mb) std::snprintf(psram, sizeof(psram), "%u MB", info.psram_mb);
  lv_label_set_text_fmt(memory, "Flash   %s     PSRAM   %s", flash, psram);
  return true;
}

bool createStatus(lv_obj_t *list) {
  // 1. 电源和外设信息
  const auto &theme = currentTheme();
  auto *card = createCard(list, 386, 178);
  if (!card || !line(card, "电源与硬件", -65, theme.accent_soft)) return false;
  for (int i = 0; i < 4; ++i) {
    view.power[i] = line(card, "", -31 + 32 * i);
    if (!view.power[i]) return false;
  }

  // 2. 每行同轴加速度和角速度，温度单独标注
  view.sensor = createCard(list, 576, 194);
  if (!view.sensor || !line(view.sensor, "QMI8658  ·  加速度与角速度", -71, theme.accent_soft)) return false;
  for (int i = 0; i < 3; ++i) {
    view.axes[i] = line(view.sensor, "", -34 + 34 * i);
    if (!view.axes[i]) return false;
  }
  view.temperature = line(view.sensor, "芯片温度   --", 68, theme.accent_soft);
  return view.temperature != nullptr;
}
}

bool createAbout(lv_obj_t *parent) {
  auto *list = createScrollList(parent);
  if (!list || !lv_obj_add_event_cb(list, onDeleted, LV_EVENT_DELETE, nullptr) ||
      !lv_obj_add_event_cb(list, onScrollBegin, LV_EVENT_SCROLL_BEGIN, nullptr)) return false;
  if (!createIdentity(list) || !createDevice(list) || !createStatus(list)) return false;
  view.timer = lv_timer_create(onRefresh, 200, nullptr);
  if (view.timer) onRefresh(view.timer);
  return view.timer != nullptr;
}
}
