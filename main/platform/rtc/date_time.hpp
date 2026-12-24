// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
#pragma once

namespace t_lucky {

// 北京时间日历，weekday 从周日 0 到周六 6。
struct DateTime {
  int year = 2000, month = 1, day = 1;
  int hour = 0, minute = 0, second = 0, weekday = 0;
  bool valid = false;
};

}
