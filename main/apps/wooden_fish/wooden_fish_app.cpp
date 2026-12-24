// Adapted from Desk Buddy WoodenFishApp, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-23 for T_lucky_2026, session state and delayed storage.
#include "apps/wooden_fish/wooden_fish_app.hpp"

#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "ui/pages/wooden_fish_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:WoodFish";
uint32_t session_count = 0;

}

void WoodenFishApp::open() {
  // 1. 页面准备好后才开始新会话
  auto *screen = WoodenFishPage::create();
  if (!screen) {
    TL_LOGE("Create wooden fish page failed");
    return;
  }

  // 2. 本次从零开始，累计和偏好沿用 RAM 中的最新值
  const auto settings = StorageNvs::instance().settings();
  session_count = 0;
  WoodenFishPage::showCounts(session_count, settings.merit);
  WoodenFishPage::showMode(settings.fish_mode);
  WoodenFishPage::showSound(settings.sound_enabled);
  lv_screen_load(screen);
  TL_LOGI("Wooden fish opened, merit=%lu", static_cast<unsigned long>(settings.merit));
}

void WoodenFishApp::handleKnock() {
  // 1. 每次按下计数一次，达到上限后不回绕
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  if (session_count < UINT32_MAX) {
    ++session_count;
  }
  if (settings.merit < UINT32_MAX) {
    ++settings.merit;
    storage.update(settings);
  }
  WoodenFishPage::showCounts(session_count, settings.merit);

  // 2. 提交敲击音，再推进木槌和上浮文字
  SoundService::instance().play(SoundEffect::WoodFish);
  WoodenFishPage::animateKnock();
}

void WoodenFishApp::nextMode() {
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.fish_mode = (settings.fish_mode + 1) % 4;
  storage.update(settings);
  WoodenFishPage::showMode(settings.fish_mode);
}

void WoodenFishApp::toggleSound() {
  // 1. 只改变交互音偏好，完成提醒不受影响
  auto &storage = StorageNvs::instance();
  auto settings = storage.settings();
  settings.sound_enabled = !settings.sound_enabled;
  storage.update(settings);
  auto &sound = SoundService::instance();
  sound.setEnabled(settings.sound_enabled);
  WoodenFishPage::showSound(settings.sound_enabled);

  // 2. 开启前公共点击音被静音过滤，此时补一次确认音
  if (settings.sound_enabled) {
    sound.play(SoundEffect::Click);
  }
}

void WoodenFishApp::clearSession() {
  session_count = 0;
  WoodenFishPage::showCounts(session_count, StorageNvs::instance().settings().merit);
}

void WoodenFishApp::close() {
  StorageNvs::instance().save();
  TL_LOGI("Wooden fish closed, session=%lu", static_cast<unsigned long>(session_count));
}

}
