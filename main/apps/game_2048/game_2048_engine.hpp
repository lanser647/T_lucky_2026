// Adapted from Desk Buddy db_game_2048_engine, Copyright 2026 Wulu, Apache-2.0.
// T_lucky_2026: bounded tiles, validated snapshots and single undo.
#pragma once

#include <cstdint>

namespace t_lucky {

enum class MoveDir { Up, Down, Left, Right };

struct Game2048State {
  uint32_t board[16]{};
  uint32_t score = 0;
  uint32_t best_score = 0;
};

struct MoveResult {
  uint32_t score_gained = 0;
  uint16_t merged_mask = 0;
  int spawn = -1;
  bool newly_won = false;
};

class Game2048Engine {
public:
  explicit Game2048Engine(uint32_t (*random)()) : random_(random) {}
  void reset();
  bool loadState(const Game2048State &state);
  const Game2048State &state() const { return state_; }
  MoveResult move(MoveDir dir);
  bool canMove() const;
  bool canUndo() const { return can_undo_ && canMove(); }
  bool undo();

private:
  int spawnTile();
  uint32_t (*random_)();
  Game2048State state_{};
  Game2048State previous_{};
  bool can_undo_ = false;
};

}
