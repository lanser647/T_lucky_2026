#pragma once

#include <cstdint>

namespace t_lucky {

class TimerApp {
public:
  static void open();
  static void close();
  static void setDuration(uint32_t seconds);
  static void toggle(bool countdown);
  static void reset(bool countdown);
  static void refresh();
  // 由全局提醒定时器消费，离开计时器页面仍有效。
  static bool takeCompletion();
};

}
