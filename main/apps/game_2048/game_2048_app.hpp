#pragma once

#include "apps/game_2048/game_2048_engine.hpp"

namespace t_lucky {

class Game2048App {
public:
  static void open();
  static void move(MoveDir direction);
  static void undo();
  static void restart();
  static void close();
  static bool flush();
};

}
