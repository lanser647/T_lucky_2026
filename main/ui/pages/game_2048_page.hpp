#pragma once

#include "apps/game_2048/game_2048_engine.hpp"
#include "lvgl.h"

namespace t_lucky {

class Game2048Page {
public:
  static lv_obj_t *create();
  static void refresh(const Game2048Engine &game, const MoveResult &result = {});
};

}
