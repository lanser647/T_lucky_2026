// Based on Desk Buddy game_2048_app, Copyright 2026 Wulu, Apache-2.0.
// T_lucky_2026: square board, warm palette, one undo and restart confirmation.
#include "ui/pages/game_2048_page.hpp"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "apps/game_2048/game_2048_app.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

constexpr uint32_t tColors[] = {0xEEDCDD, 0xFFF9F6, 0xFBE5E2, 0xF7C5BF, 0xEFA7A4, 0xDF858E,
                                0xB74563, 0xEDB58E, 0xDB9678, 0xA05B7E, 0x90577E, 0x864767};
struct GameView {
  lv_obj_t *screen;
  lv_obj_t *board;
  lv_obj_t *tiles[16];
  lv_obj_t *score;
  lv_obj_t *best;
  lv_obj_t *undo;
  lv_obj_t *notice;
  lv_obj_t *message;
  lv_obj_t *proceed;
  lv_obj_t *confirm;
  lv_point_t start;
  bool tracking;
};

GameView view{};

void onDeleted(lv_event_t *) {
  view = {};
  Game2048App::close();
}

void onBoardTouch(lv_event_t *event) {
  // 1. 锁定棋盘，丢失按压时取消本次滑动
  auto *touch = lv_event_get_indev(event);
  const auto code = lv_event_get_code(event);
  if (!touch || code == LV_EVENT_PRESS_LOST) {
    view.tracking = false;
    return;
  }
  if (code == LV_EVENT_PRESSED) {
    lv_indev_get_point(touch, &view.start);
    view.tracking = true;
    return;
  }

  // 2. 松手只处理一次，忽略轻点和接近对角线的滑动
  if (code != LV_EVENT_RELEASED || !view.tracking) {
    return;
  }
  view.tracking = false;
  lv_point_t point;
  lv_indev_get_point(touch, &point);
  const int dx = point.x - view.start.x;
  const int dy = point.y - view.start.y;
  if (std::abs(dx) >= 28 && std::abs(dx) * 4 > std::abs(dy) * 5) {
    Game2048App::move(dx > 0 ? MoveDir::Right : MoveDir::Left);
  } else if (std::abs(dy) >= 28 && std::abs(dy) * 4 > std::abs(dx) * 5) {
    Game2048App::move(dy > 0 ? MoveDir::Down : MoveDir::Up);
  }
}

void onUndo(lv_event_t *) {
  Game2048App::undo();
}

void onRestart(lv_event_t *) {
  lv_obj_remove_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
}

void onCancel(lv_event_t *) {
  lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
}

void onConfirm(lv_event_t *) {
  onCancel(nullptr);
  Game2048App::restart();
}

void onContinue(lv_event_t *) {
  lv_obj_add_flag(view.notice, LV_OBJ_FLAG_HIDDEN);
}

void onScale(void *object, int32_t value) {
  lv_obj_set_style_transform_scale(static_cast<lv_obj_t *>(object), value, 0);
}

void paintTile(lv_obj_t *tile, uint32_t value, int scale) {
  // 1. 按数值选颜色和字号，撤销或快速操作先取消旧动画
  const auto &theme = currentTheme();
  lv_anim_delete(tile, onScale);
  onScale(tile, 256);
  unsigned level = 0;
  for (auto n = value; n > 1 && level < 11; n >>= 1) {
    ++level;
  }
  uint32_t tile_bg = tColors[level];
  if (level == 0) tile_bg = theme.tile_empty;
  else if (level == 1) tile_bg = theme.tile_2;
  else if (level == 2) tile_bg = theme.tile_4;
  lv_obj_set_style_bg_color(tile, lv_color_hex(tile_bg), 0);
  auto *label = lv_obj_get_child(tile, 0);
  if (!value) {
    lv_label_set_text_static(label, "");
    return;
  }
  const auto *font = value < 1000 ? &lv_font_montserrat_28 :
                     value < 100000 ? &ui_zh_20 : &lv_font_montserrat_14;
  lv_obj_set_style_text_font(label, font, 0);
  const uint32_t fg = (level == 6 || level >= 9) ? 0xFFFFFF
                      : (level <= 2 ? theme.tile_text_light : 0x36262C);
  lv_obj_set_style_text_color(label, lv_color_hex(fg), 0);
  lv_label_set_text_fmt(label, "%u", unsigned(value));

  // 2. 新块从小放大，合并块从稍大回弹
  if (scale != 256) {
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, tile);
    lv_anim_set_exec_cb(&animation, onScale);
    lv_anim_set_values(&animation, scale, 256);
    lv_anim_set_duration(&animation, 140);
    lv_anim_set_path_cb(&animation, lv_anim_path_overshoot);
    lv_anim_start(&animation);
  }
}

bool createBoard() {
  // 1. 棋盘独占触摸，内部数字不接收事件
  const auto &theme = currentTheme();
  view.board = lv_obj_create(view.screen);
  if (!view.board) {
    return false;
  }
  styleSurface(view.board, theme.board_bg, 22);
  lv_obj_set_size(view.board, 328, 328);
  lv_obj_set_pos(view.board, 76, 136);
  lv_obj_add_flag(view.board, LV_OBJ_FLAG_PRESS_LOCK);
  for (auto code : {LV_EVENT_PRESSED, LV_EVENT_PRESS_LOST, LV_EVENT_RELEASED}) {
    if (!lv_obj_add_event_cb(view.board, onBoardTouch, code, nullptr)) {
      return false;
    }
  }

  // 2. 一次创建十六格，移动后只更新样式和文字
  for (int i = 0; i < 16; ++i) {
    auto *tile = view.tiles[i] = lv_obj_create(view.board);
    if (!tile) {
      return false;
    }
    styleSurface(tile, theme.tile_empty, 14);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(tile, 72, 72);
    lv_obj_set_pos(tile, 8 + i % 4 * 80, 8 + i / 4 * 80);
    lv_obj_set_style_transform_pivot_x(tile, 36, 0);
    lv_obj_set_style_transform_pivot_y(tile, 36, 0);
    auto *label = createLabel(tile, "", &ui_zh_20, theme.text);
    if (!label) {
      return false;
    }
    lv_obj_center(label);
  }
  return true;
}

bool createDialogs() {
  // 1. 胜利或死局只覆盖棋盘，仍可撤销、重开和返回
  const auto &theme = currentTheme();
  view.notice = lv_obj_create(view.board);
  view.confirm = lv_obj_create(view.screen);
  if (!view.notice || !view.confirm) {
    return false;
  }
  styleSurface(view.notice, theme.card, 22);
  lv_obj_set_size(view.notice, 328, 328);
  lv_obj_set_style_bg_opa(view.notice, LV_OPA_90, 0);
  view.message = createLabel(view.notice, "", &ui_zh_20, theme.text);
  view.proceed = createAction(view.notice, "继续挑战", 180, 56, onContinue);
  if (!view.message || !view.proceed) {
    return false;
  }
  lv_obj_align(view.proceed, LV_ALIGN_CENTER, 0, 36);

  // 2. 确认重开时遮住整屏，取消后恢复原有胜负提示
  styleSurface(view.confirm, theme.bg, 0);
  lv_obj_set_style_bg_opa(view.confirm, LV_OPA_90, 0);
  lv_obj_set_size(view.confirm, 480, 480);
  lv_obj_add_flag(view.confirm, LV_OBJ_FLAG_HIDDEN);
  auto *title = createLabel(view.confirm, "确定重新开始？", &ui_zh_20, theme.text);
  auto *cancel = createAction(view.confirm, "取消", 144, 60, onCancel);
  auto *yes = createAction(view.confirm, "重开", 144, 60, onConfirm);
  if (!title || !cancel || !yes) {
    return false;
  }
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -46);
  lv_obj_set_pos(cancel, 88, 250);
  lv_obj_set_pos(yes, 248, 250);
  lv_obj_set_style_bg_color(yes, lv_color_hex(theme.primary), 0);
  return true;
}

lv_obj_t *createScore(int x, const char *caption) {
  const auto &theme = currentTheme();
  auto *name = createLabel(view.screen, caption, &ui_zh_20, theme.accent_soft);
  auto *score = createLabel(view.screen, "", &ui_zh_20, theme.text);
  if (!name || !score) {
    return nullptr;
  }
  lv_obj_align(name, LV_ALIGN_TOP_MID, x, 78);
  lv_obj_align(score, LV_ALIGN_TOP_MID, x, 102);
  return score;
}

}

lv_obj_t *Game2048Page::create() {
  // 1. 导航与计分区域
  if (view.screen) {
    return nullptr;
  }
  view.screen = createAppScreen("2048", onDeleted);
  if (!view.screen) {
    return nullptr;
  }
  auto *restart = createAction(view.screen, "重开", 90, 48, onRestart);
  view.undo = createAction(view.screen, "撤销", 90, 48, onUndo);
  view.score = createScore(-140, "得分");
  view.best = createScore(140, "最高分");

  // 2. 分离重开与撤销，失败时统一随屏回收
  if (!restart || !view.undo || !view.score || !view.best || !createBoard() || !createDialogs()) {
    lv_obj_delete(view.screen);
    return nullptr;
  }
  lv_obj_set_pos(restart, 366, 24);
  lv_obj_set_pos(view.undo, 195, 80);
  lv_obj_set_style_opa(view.undo, LV_OPA_40, LV_STATE_DISABLED);
  return view.screen;
}

void Game2048Page::refresh(const Game2048Engine &game, const MoveResult &result) {
  // 1. 刷新得分、撤销和棋盘
  const auto &state = game.state();
  lv_label_set_text_fmt(view.score, "%u", unsigned(state.score));
  lv_label_set_text_fmt(view.best, "%u", unsigned(state.best_score));
  lv_obj_set_state(view.undo, LV_STATE_DISABLED, !game.canUndo());
  for (int i = 0; i < 16; ++i) {
    const bool merged = result.merged_mask & (1U << i);
    paintTile(view.tiles[i], state.board[i], result.spawn == i ? 150 : merged ? 280 : 256);
  }

  // 2. 死局优先于继续挑战
  const bool over = !game.canMove();
  lv_obj_set_flag(view.notice, LV_OBJ_FLAG_HIDDEN, !over && !result.newly_won);
  lv_obj_set_flag(view.proceed, LV_OBJ_FLAG_HIDDEN, over);
  lv_obj_align(view.message, LV_ALIGN_CENTER, 0, over ? 0 : -35);
  lv_label_set_text_static(view.message, over ? "本局结束" : "合成 2048 啦！");
}

}
