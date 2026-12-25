#pragma once

#include <cstdint>

#include "platform/rtc/date_time.hpp"

namespace t_lucky {

constexpr unsigned tMaxAlarms = 5;

enum class AlarmTone : uint8_t { Energetic = 0, Gentle = 1 };

// 北京时间日历秒，起点是 2023-12-31 00:00，0 表示无目标。
struct Alarm {
  uint32_t once_at = 0;
  uint32_t last_fired = 0;
  uint8_t hour = 7;
  uint8_t minute = 30;
  uint8_t weekdays = 0; // bit0 周日 ... bit6 周六
  uint8_t enabled = 1;
  AlarmTone tone = AlarmTone::Energetic;
};

struct AlarmList {
  uint32_t count = 0;
  Alarm items[tMaxAlarms]{};
};

class AlarmScheduler {
public:
  static uint32_t seconds(const DateTime &date);
  static DateTime dateTime(uint32_t seconds);
  static bool valid(const AlarmList &list);
  static bool prepare(Alarm &alarm, uint32_t now);
  static uint32_t next(const Alarm &alarm, uint32_t now);
  static uint32_t earliest(const AlarmList &list, uint32_t now);
  static bool fire(AlarmList &list, uint32_t target, AlarmTone *tone = nullptr);
  static bool expirePast(AlarmList &list, uint32_t now);
};

}
