// Adapted from Desk Buddy db_game_2048_engine, Copyright 2026 Wulu, Apache-2.0.
// T_lucky_2026: one index map for all directions, bounded arithmetic and undo.
#include "apps/game_2048/game_2048_engine.hpp"

#include <algorithm>
#include <iterator>

namespace t_lucky {
namespace {

// 4×4 可达数字以内留足余量，十进制最多七位。得分饱和在最大的 4 的倍数。
constexpr uint32_t tMaxTile = 1U << 20;
constexpr uint32_t tMaxScore = UINT32_MAX - 3;

int cellIndex(MoveDir dir, int line, int offset) {
  if (dir == MoveDir::Right || dir == MoveDir::Down) {
    offset = 3 - offset;
  }
  return (dir == MoveDir::Left || dir == MoveDir::Right) ? line * 4 + offset : offset * 4 + line;
}

bool hasWon(const Game2048State &state) {
  return *std::max_element(std::begin(state.board), std::end(state.board)) >= 2048;
}

}

void Game2048Engine::reset() {
  // 1. 保留最高分并清除撤销记录
  const auto best = state_.best_score;
  state_ = {};
  state_.best_score = best;
  can_undo_ = false;

  // 2. 在两个不同空格落子
  spawnTile();
  spawnTile();
}

bool Game2048Engine::loadState(const Game2048State &state) {
  // 1. 拒绝损坏的棋盘和不一致的分数，不部分覆盖当前局
  unsigned count = 0;
  for (auto value : state.board) {
    if (value && (value < 2 || value > tMaxTile || (value & (value - 1)))) {
      return false;
    }
    count += value != 0;
  }
  if (count < 2 || state.best_score < state.score || state.score % 4 || state.best_score % 4) {
    return false;
  }

  // 2. 胜利与死局从棋盘推导，旧局不能撤销到新局
  state_ = state;
  can_undo_ = false;
  return true;
}

int Game2048Engine::spawnTile() {
  // 1. 列出空格
  int empty[16];
  unsigned count = 0;
  for (int i = 0; i < 16; ++i) {
    if (!state_.board[i]) {
      empty[count++] = i;
    }
  }
  if (!count) {
    return -1;
  }

  // 2. 随机选位置，约九成出 2，一成出 4
  const int index = empty[random_() % count];
  state_.board[index] = random_() % 10 ? 2 : 4;
  return index;
}

bool Game2048Engine::canMove() const {
  for (int i = 0; i < 16; ++i) {
    const auto value = state_.board[i];
    if (!value || (value < tMaxTile && ((i % 4 < 3 && value == state_.board[i + 1]) ||
                                        (i < 12 && value == state_.board[i + 4])))) {
      return true;
    }
  }
  return false;
}

MoveResult Game2048Engine::move(MoveDir dir) {
  const auto before = state_;
  MoveResult result;
  for (int line = 0; line < 4; ++line) {
    // 1. 沿移动方向读取一行或一列，去掉空格
    uint32_t compact[4]{};
    int count = 0;
    for (int i = 0; i < 4; ++i) {
      const auto value = before.board[cellIndex(dir, line, i)];
      if (value) {
        compact[count++] = value;
      }
    }

    // 2. 合并后跳过两个输入，输出不再参与本次合并
    int input = 0;
    for (int i = 0; i < 4; ++i) {
      const int index = cellIndex(dir, line, i);
      auto value = input < count ? compact[input++] : 0;
      if (input < count && value < tMaxTile && value == compact[input]) {
        ++input;
        value *= 2;
        result.score_gained += value;
        result.merged_mask |= 1U << index;
      }
      state_.board[index] = value;
    }
  }

  // 3. 无效移动不消耗随机数和撤销机会
  if (std::equal(std::begin(before.board), std::end(before.board), state_.board)) {
    return result;
  }
  previous_ = before;
  can_undo_ = true;
  state_.score += std::min(tMaxScore - state_.score, result.score_gained);
  state_.best_score = std::max(state_.best_score, state_.score);
  result.newly_won = !hasWon(before) && hasWon(state_);
  result.spawn = spawnTile();
  return result;
}

bool Game2048Engine::undo() {
  if (!canUndo()) {
    return false;
  }
  previous_.best_score = state_.best_score;
  state_ = previous_;
  can_undo_ = false;
  return true;
}

}
