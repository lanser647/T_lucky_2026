#pragma once

#include "modules/alarm/alarm_scheduler.hpp"

namespace t_lucky {

class AlarmApp {
public:
  static void open();
  static void refresh();
  static void edit(unsigned index);
  static void toggle(unsigned index, bool enabled);
  static bool save(unsigned index, const Alarm &draft);
  static bool remove(unsigned index);
};

}
