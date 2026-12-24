// Host-only tests. Build command in 4747/stage4/test-checklist.md.
// Merge cases adapted from Desk Buddy tests, Copyright 2026 Wulu, Apache-2.0.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "apps/game_2048/game_2048_engine.hpp"
#include "apps/timer/countdown_timer.hpp"
#include "modules/alarm/alarm_scheduler.hpp"

namespace {

using namespace t_lucky;
using Schedule = AlarmScheduler;

uint32_t calls = 0;
uint32_t randomTile() {
  return ++calls;
}

void checkGame() {
  // 1. 开局、无效移动与压缩合并
  Game2048Engine game(randomTile);
  game.reset();
  unsigned tiles = 0;
  for (auto value : game.state().board) {
    tiles += value != 0;
  }
  assert(tiles == 2 && !game.canUndo());
  assert(game.loadState({{2, 4}}));
  const auto saved_calls = calls;
  assert(game.move(MoveDir::Left).spawn == -1 && calls == saved_calls);
  assert(!game.undo());
  assert(game.loadState({{2, 2, 2, 2, 2, 2, 4}}));
  auto move = game.move(MoveDir::Left);
  assert(move.spawn >= 0 && move.merged_mask == 19 && move.score_gained == 12);
  for (int i : {0, 1, 4, 5}) {
    assert(game.state().board[i] == 4);
  }
  assert(game.undo() && !game.undo());
  assert(game.state().best_score == 12 && !game.state().score);

  // 2. 四向映射、继续游戏、越界与存档
  assert(game.loadState({{1024, 0, 1024}, 100, 100}));
  move = game.move(MoveDir::Right);
  assert(move.newly_won && game.state().board[3] == 2048 && game.state().score == 2148);
  const auto saved = game.state();
  assert(game.move(MoveDir::Down).spawn >= 0);
  assert(game.loadState(saved) && !game.canUndo());
  assert(!game.loadState({}) && !game.loadState({{1, 2}}) && !game.loadState({{2, 3}}));
  assert(!game.loadState({{2, 2}, 100, 4}) && !game.loadState({{2, 2}, 3, 4}));
  assert(!std::memcmp(&game.state(), &saved, sizeof(saved)));
  assert(game.loadState({{32768, 0, 0, 0, 32768}, UINT32_MAX - 3, UINT32_MAX - 3}));
  assert(game.move(MoveDir::Up).score_gained == 65536);
  assert(game.state().board[0] == 65536 && game.state().score == UINT32_MAX - 3);
  assert(game.loadState({{2,4,2,4, 4,2,4,2, 2,4,2,4, 4,2,4,2}}));
  assert(!game.canMove() && game.move(MoveDir::Up).spawn < 0);
  assert(game.loadState({{2,4,2,4, 4,2,4,2, 2,4,2,4, 4,2,4,4}}));
  assert(game.canMove());
  assert(game.move(MoveDir::Right).spawn >= 0);
  assert(game.move(MoveDir::Right).spawn == -1 && game.canUndo());
}

void checkTimers() {
  // 1. 两者独立运行，暂停期不计入
  Stopwatch watch;
  CountdownTimer timer;
  assert(timer.durationSeconds() == 300 && !timer.setDuration(86400));
  assert(timer.setDuration(0) && !timer.start(0));
  assert(timer.setDuration(86399) && timer.start(1000));
  watch.start(1000);
  assert(!timer.setDuration(20) && !timer.start(2000));
  assert(!timer.pause(2080) && timer.remainingMs(100000) == 86397920);
  watch.pause(3020);
  assert(watch.elapsedMs(90000000) == 2020);
  watch.start(5000);
  assert(watch.elapsedMs(5010) == 2030);
  assert(timer.start(100000));
  assert(!timer.tick(86497919) && timer.tick(86497920) && !timer.tick(86497921));

  // 2. 迟到、边界暂停、手动复位
  assert(timer.setDuration(1) && timer.start(0) && timer.pause(1000));
  assert(!timer.tick(2000) && timer.start(2000) && timer.tick(999999999));
  assert(timer.start(0));
  timer.reset();
  watch.reset();
  assert(!timer.tick(1000) && watch.elapsedMs(80000) == 0 && timer.remainingMs(1000) == 1000);
}

uint32_t at(int year, int month, int day, int hour = 0, int minute = 0, int second = 0) {
  return Schedule::seconds({year,month,day,hour,minute,second,0,true});
}

void checkAlarms() {
  // 1. 整个 RTC 年份窗口按天往返，检查闰年和星期
  assert(!at(2025,2,29) && !at(2023,12,31) && !at(2100,1,1));
  for (auto day = at(2024,1,1); day <= at(2099,12,31); day += 86400) {
    assert(Schedule::seconds(Schedule::dateTime(day)) == day);
  }
  assert(Schedule::dateTime(at(2024,1,1)).weekday == 1);
  Alarm alarm{};
  const auto now = at(2024,2,28,23,59,59);
  assert(Schedule::prepare(alarm, now) && alarm.once_at == at(2024,2,29,7,30));
  assert(Schedule::prepare(alarm, at(2024,2,29,7,30)) && alarm.once_at == at(2024,3,1,7,30));
  assert(Schedule::prepare(alarm, at(2026,12,31,23)) && alarm.once_at == at(2027,1,1,7,30));
  assert(!Schedule::prepare(alarm, at(2099,12,31,23)));

  // 2. 周日、周一、跨周、同刻合并，回拨后不重复
  AlarmList list{};
  list.count = 3;
  const auto sunday = at(2026,12,27,7,30);
  const auto monday = at(2026,12,28,7,30);
  list.items[1].weekdays = 2;
  list.items[2].weekdays = 127;
  for (unsigned i = 0; i < list.count; ++i) {
    assert(Schedule::prepare(list.items[i], sunday));
  }
  assert(Schedule::valid(list) && Schedule::earliest(list, sunday) == monday);
  assert(Schedule::fire(list, monday) && !Schedule::fire(list, monday));
  assert(!list.items[0].enabled && list.items[1].enabled && list.items[2].enabled);
  assert(Schedule::valid(list) && Schedule::next(list.items[1], sunday) == at(2027,1,4,7,30));
  assert(Schedule::earliest(list, sunday) == at(2026,12,29,7,30));
  alarm.weekdays = 1;
  assert(Schedule::prepare(alarm, sunday) && Schedule::next(alarm,sunday) == at(2027,1,3,7,30));

  // 3. 校时前跳，过期一次性静默关闭，禁用、异常记录与重启快照
  assert(Schedule::prepare(list.items[0], sunday));
  assert(Schedule::expirePast(list, monday + 1));
  assert(!list.items[0].enabled && !list.items[0].last_fired);
  for (auto &entry : list.items) {
    entry.enabled = 0;
  }
  const auto recovered = list;
  assert(!Schedule::earliest(recovered, now) && Schedule::valid(recovered));
  list.items[0].weekdays = 128;
  assert(!Schedule::valid(list));
  list.count = 6;
  assert(!Schedule::valid(list));
}

}

int main() {
  checkGame();
  checkTimers();
  checkAlarms();
  std::puts("stage4 core OK");
}
