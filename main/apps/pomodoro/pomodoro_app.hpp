#pragma once

namespace t_lucky {

// 以下入口和计时回调都在 LVGL 任务运行。
class PomodoroApp {
public:
  static void open();
  static void toggle();
  static void reset();
  static void adjust(bool increase);
  static void close();
};

}
