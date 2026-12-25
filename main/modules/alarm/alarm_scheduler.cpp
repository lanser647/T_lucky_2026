#include "modules/alarm/alarm_scheduler.hpp"

#include <algorithm>
#include <chrono>

namespace t_lucky {
namespace {

using namespace std::chrono;
constexpr sys_days tOrigin = 2023y / December / 31;
constexpr uint32_t tDay = 86400;
constexpr uint32_t tEnd = (sys_days(2100y / January / 1) - tOrigin).count() * tDay;

uint32_t timeOfDay(const Alarm &alarm) {
  return alarm.hour * 3600 + alarm.minute * 60;
}

bool matches(const Alarm &alarm, uint32_t target) {
  if (target < tDay || target >= tEnd || timeOfDay(alarm) != target % tDay) {
    return false;
  }
  return alarm.weekdays ? (alarm.weekdays & (1U << (target / tDay % 7))) : alarm.once_at == target;
}

}

uint32_t AlarmScheduler::seconds(const DateTime &date) {
  // 1. 仅接收当前 RTC 支持的有效日历
  const year_month_day day{year(date.year), month(date.month), std::chrono::day(date.day)};
  if (!date.valid || date.year < 2024 || date.year > 2099 || !day.ok() ||
      date.hour < 0 || date.hour > 23 || date.minute < 0 || date.minute > 59 ||
      date.second < 0 || date.second > 59) {
    return 0;
  }

  // 2. 固定东八区无夏令时，日内偏移直接相加
  return (sys_days(day) - tOrigin).count() * tDay + date.hour * 3600 + date.minute * 60 + date.second;
}

DateTime AlarmScheduler::dateTime(uint32_t value) {
  if (value < tDay || value >= tEnd) {
    return {};
  }
  const year_month_day date{tOrigin + days(value / tDay)};
  return {int(date.year()), int(unsigned(date.month())), int(unsigned(date.day())),
          int(value / 3600 % 24), int(value / 60 % 60), int(value % 60), int(value / tDay % 7), true};
}

bool AlarmScheduler::valid(const AlarmList &list) {
  if (list.count > tMaxAlarms) {
    return false;
  }
  for (unsigned i = 0; i < list.count; ++i) {
    const auto &alarm = list.items[i];
    if (alarm.hour >= 24 || alarm.minute >= 60 || alarm.weekdays > 127 || alarm.enabled > 1 ||
        static_cast<uint8_t>(alarm.tone) > static_cast<uint8_t>(AlarmTone::Gentle) ||
        (alarm.weekdays && alarm.once_at) || (!alarm.weekdays && !matches(alarm, alarm.once_at)) ||
        (alarm.last_fired && !matches(alarm, alarm.last_fired)) ||
        (!alarm.weekdays && alarm.enabled && alarm.last_fired)) {
      return false;
    }
  }
  return true;
}

bool AlarmScheduler::prepare(Alarm &alarm, uint32_t now) {
  // 1. 用户主动设定新时间，未选星期则固定到今天或明天
  if (!now || now >= tEnd || alarm.hour >= 24 || alarm.minute >= 60 || alarm.weekdays > 127) {
    return false;
  }
  alarm.once_at = 0;
  alarm.last_fired = 0;
  alarm.enabled = 1;
  if (!alarm.weekdays) {
    alarm.once_at = now / tDay * tDay + timeOfDay(alarm);
    if (alarm.once_at <= now) {
      alarm.once_at += tDay;
    }
  }

  // 2. 拒绝超过硬件年份窗口的目标
  return next(alarm, now) != 0;
}

uint32_t AlarmScheduler::next(const Alarm &alarm, uint32_t now) {
  // 1. 一次性目标不随校时滚动，重复目标跳过已消费的时间
  if (!alarm.enabled || !now || now >= tEnd) {
    return 0;
  }
  const auto after = std::max(now, alarm.last_fired);
  if (!alarm.weekdays) {
    return alarm.once_at > after && alarm.once_at < tEnd ? alarm.once_at : 0;
  }

  // 2. 从今天到下周同一天，至少覆盖每一个星期
  uint32_t candidate = after / tDay * tDay + timeOfDay(alarm);
  for (int i = 0; i <= 7 && candidate < tEnd; ++i, candidate += tDay) {
    if (candidate > after && matches(alarm, candidate)) {
      return candidate;
    }
  }
  return 0;
}

uint32_t AlarmScheduler::earliest(const AlarmList &list, uint32_t now) {
  uint32_t target = 0;
  for (unsigned i = 0; i < list.count; ++i) {
    const auto candidate = next(list.items[i], now);
    if (candidate && (!target || candidate < target)) {
      target = candidate;
    }
  }
  return target;
}

bool AlarmScheduler::fire(AlarmList &list, uint32_t target, AlarmTone *tone) {
  // 同刻命中全部结算，调用方只发布一个响铃事件；命中包含激昂时按激昂响铃。
  bool fired = false;
  AlarmTone chosen = AlarmTone::Gentle;
  for (unsigned i = 0; i < list.count; ++i) {
    auto &alarm = list.items[i];
    if (alarm.enabled && target > alarm.last_fired && matches(alarm, target)) {
      alarm.last_fired = target;
      alarm.enabled = alarm.weekdays != 0;
      if (alarm.tone == AlarmTone::Energetic) {
        chosen = AlarmTone::Energetic;
      }
      fired = true;
    }
  }
  if (fired && tone) {
    *tone = chosen;
  }
  return fired;
}

bool AlarmScheduler::expirePast(AlarmList &list, uint32_t now) {
  bool changed = false;
  for (unsigned i = 0; i < list.count; ++i) {
    auto &alarm = list.items[i];
    if (alarm.enabled && !alarm.weekdays && alarm.once_at <= now) {
      alarm.enabled = 0;
      changed = true;
    }
  }
  return changed;
}

}
