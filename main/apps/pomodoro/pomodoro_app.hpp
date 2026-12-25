#pragma once

#include <cstdint>

#include "apps/pomodoro/pomodoro_timer.hpp"

namespace t_lucky {

// 除 flush() 在关机阶段由硬件任务调用外，其余入口与回调均在 LVGL 任务运行。
class PomodoroApp {
public:
  static void open();
  static void toggle();
  static void finish();
  static void adjust(bool increase);
  static bool setMode(PomodoroMode mode);
  static bool selectItem(uint8_t item_id);
  static uint8_t selectedItem();
  static PomodoroState state();
  static void onItemsUpdated();
  static void close();
  static void prepareShutdown();
  static void resumeAfterShutdown();
  static bool flush();
};

}
