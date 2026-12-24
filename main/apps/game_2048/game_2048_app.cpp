#include "apps/game_2048/game_2048_app.hpp"

#include "esp_random.h"
#include "esp_timer.h"
#include "modules/audio/sound_service.hpp"
#include "modules/log/log.hpp"
#include "modules/storage/storage_nvs.hpp"
#include "ui/pages/game_2048_page.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:2048";
constexpr const char *tKey = "game_v1";
constexpr int64_t tCheckpointUs = 60000000;

struct GameRecord {
  uint32_t version = 1;
  Game2048State state;
};
static_assert(sizeof(GameRecord) == 76);

Game2048Engine game(esp_random);
bool loaded = false;
bool dirty = false;
bool writable = true;
int64_t last_save_us = 0;

void saveProgress(bool force) {
  // 1. 仅活跃对局检查限频，退出、胜利和死局立即提交
  const auto now = esp_timer_get_time();
  if (!dirty || !writable || (!force && now - last_save_us < tCheckpointUs)) {
    return;
  }

  // 2. 写失败仍保留最新进度，下个检查点再试
  last_save_us = now;
  const GameRecord record{1, game.state()};
  if (StorageNvs::instance().writeRecord(tKey, &record, sizeof(record))) {
    dirty = false;
    TL_LOGI("Saved score=%u best=%u", unsigned(record.state.score), unsigned(record.state.best_score));
  }
}

void restoreGame() {
  // 1. 每次开机仅首次进入时读取，之后保留 RAM 中的对局
  GameRecord record{};
  const auto status = StorageNvs::instance().readRecord(tKey, &record, sizeof(record));
  loaded = true;
  last_save_us = esp_timer_get_time();
  writable = status != RecordStatus::Error;
  if (status == RecordStatus::Loaded && record.version == 1 && game.loadState(record.state)) {
    TL_LOGI("Restored score=%u", unsigned(record.state.score));
    return;
  }

  // 2. 空存档从新局开始，损坏的数据只在实际玩过后替换
  if (status != RecordStatus::Missing) {
    TL_LOGW("Game unavailable or invalid, starting fresh");
  }
  game.reset();
  dirty = status == RecordStatus::Missing;
}

}

void Game2048App::open() {
  // 1. 恢复对局
  if (!loaded) {
    restoreGame();
  }

  // 2. 创建独立屏幕，再按当前棋盘恢复死局提示
  auto *screen = Game2048Page::create();
  if (!screen) {
    TL_LOGE("Create game failed");
    return;
  }
  Game2048Page::refresh(game);
  lv_screen_load(screen);
  TL_LOGI("Game opened");
}

void Game2048App::move(MoveDir direction) {
  // 1. 只在有效移动后绘制，只有合并才提交短音
  const auto result = game.move(direction);
  if (result.spawn < 0) {
    return;
  }
  if (result.merged_mask) {
    SoundService::instance().play(SoundEffect::Click);
  }
  Game2048Page::refresh(game, result);

  // 2. 保存关键节点
  dirty = true;
  saveProgress(result.newly_won || !game.canMove());
}

void Game2048App::undo() {
  if (game.undo()) {
    dirty = true;
    Game2048Page::refresh(game);
    TL_LOGI("Move undone");
  }
}

void Game2048App::restart() {
  // 1. 用户确认后重置对局
  game.reset();
  Game2048Page::refresh(game);

  // 2. 立即更新存档
  dirty = true;
  saveProgress(true);
  TL_LOGI("Game restarted");
}

bool Game2048App::flush() {
  saveProgress(true);
  return !dirty;
}

void Game2048App::close() {
  flush();
}

}
