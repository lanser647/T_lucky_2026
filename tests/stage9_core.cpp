#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "apps/pomodoro/pomodoro_timer.hpp"
#include "apps/pomodoro/study_logic.hpp"

namespace {

using namespace t_lucky;

// 将北京时间年月日时分秒换算为 UTC Unix 秒（固定 UTC+8，无主机时区依赖）。
time_t beijingEpoch(int y, int m, int d, int hh, int mm, int ss) {
  auto daysFromCivil = [](int64_t year, unsigned month, unsigned day) -> int64_t {
    year -= month <= 2;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
  };
  const int64_t days = daysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
  const int64_t local_s = days * 86400LL + hh * 3600LL + mm * 60LL + ss;
  return static_cast<time_t>(local_s - 8LL * 3600);
}

bool mockGlyphCheck(uint32_t cp) {
  // 拒绝 emoji 和生僻拓展 B 区字符，允许 ASCII 与常用汉字测试集。
  return cp <= 0x9FFF;
}

void testPomodoroTimer() {
  PomodoroTimer t;
  assert(t.mode() == PomodoroMode::Countdown);
  assert(t.state() == PomodoroState::Idle);
  assert(t.setDurationMinutes(10));

  // 1. 倒计时暂停不计入有效时间，中途结束不增完成轮数，检查点不重复累计
  t.start(1000);
  assert(!t.setMode(PomodoroMode::Countup)); // 运行中禁止切模式
  assert(!t.tick(181000));                   // 运行 180s
  assert(t.takeUnsettledSeconds() == 180);
  assert(t.takeUnsettledSeconds() == 0);

  assert(!t.pause(241000)); // 再运行 60s -> 累计 240s
  assert(t.state() == PomodoroState::Paused);
  assert(!t.setMode(PomodoroMode::Countup)); // 暂停中禁止切模式
  assert(t.takeUnsettledSeconds() == 60);

  t.start(500000);          // 暂停了 259s，不应计入
  assert(!t.tick(530000));  // 再运行 30s
  assert(t.takeUnsettledSeconds() == 30);
  assert(t.elapsedSeconds() == 270);
  assert(t.completedCount() == 0);

  // 2. 倒计时自然到期准确截齐时长并计数
  t.reset();
  assert(t.setDurationMinutes(5));
  t.start(0);
  assert(t.tick(305000)); // 定时器晚到 5s，仍只计 300s
  assert(t.state() == PomodoroState::Finished);
  assert(t.completedCount() == 1);
  assert(t.takeUnsettledSeconds() == 300);

  // 3. 正计时无限累加、超过 1 小时且外圈按 60s 循环
  t.reset();
  assert(t.setMode(PomodoroMode::Countup));
  t.start(10000);
  assert(!t.tick(3675000)); // 经过 3665s = 1h 01m 05s
  assert(t.state() == PomodoroState::Running);
  assert(t.displaySeconds() == 3665);
  assert(t.arcValue() == static_cast<int>(5000ULL * 1000ULL / 60000ULL));
  assert(t.takeUnsettledSeconds() == 3665);
}

void testStudyDayAndSplit() {
  // 1. 凌晨 04:00 学习日归属边界
  assert(studyDayKeyFromUtc(beijingEpoch(2026, 12, 25, 23, 50, 0)) == 20261225);
  assert(studyDayKeyFromUtc(beijingEpoch(2026, 12, 26, 1, 30, 0)) == 20261225);
  assert(studyDayKeyFromUtc(beijingEpoch(2026, 12, 26, 3, 59, 59)) == 20261225);
  assert(studyDayKeyFromUtc(beijingEpoch(2026, 12, 26, 4, 0, 0)) == 20261226);

  // 2. 未校时暂存到 day_key=0，校时后原地绑定不误清零
  DailyStudyStats stats{};
  assert(recordStudySegment(stats, 1, 600, 0, false) == 600);
  assert(stats.day_key == 0);
  assert(stats.durations_s[1] == 600);

  const time_t t_before_4 = beijingEpoch(2026, 12, 26, 3, 45, 0);
  assert(syncStudyDay(stats, t_before_4, true));
  assert(stats.day_key == 20261225);
  assert(stats.durations_s[1] == 600); // 保留未校时期间累计

  // 3. 跨凌晨 04:00 切分：从 03:45 连续运行 25 分钟到 04:10，新学习日只记 04:00 后 10 分钟（600s）
  const time_t t_after_4 = beijingEpoch(2026, 12, 26, 4, 10, 0);
  assert(recordStudySegment(stats, 2, 1500, t_after_4, true) == 600);
  assert(stats.day_key == 20261226);
  assert(stats.durations_s[1] == 0);   // 昨日清零
  assert(stats.durations_s[2] == 600); // 仅 04:00..04:10

  // 4. 同日后续累计正常叠加，时间略回拨不清零
  const time_t t_later = beijingEpoch(2026, 12, 26, 5, 0, 0);
  assert(recordStudySegment(stats, 2, 900, t_later, true) == 900);
  assert(stats.durations_s[2] == 1500);
  assert(!syncStudyDay(stats, t_before_4, true));
  assert(stats.day_key == 20261226);
  assert(stats.durations_s[2] == 1500);
}

void testNameValidationAndJson() {
  StudyItemName out{};
  assert(validateStudyItemName("  临床医学  ", out, mockGlyphCheck) == StudyNameError::Ok);
  assert(std::strcmp(out.text, "临床医学") == 0);
  assert(validateStudyItemName("六个中文字符", out, mockGlyphCheck) == StudyNameError::Ok);
  assert(validateStudyItemName("七个中文字符超", out, mockGlyphCheck) == StudyNameError::TooLong);
  assert(validateStudyItemName("123456789012", out, mockGlyphCheck) == StudyNameError::Ok);
  assert(validateStudyItemName("1234567890123", out, mockGlyphCheck) == StudyNameError::TooLong);
  assert(validateStudyItemName("   ", out, mockGlyphCheck) == StudyNameError::Empty);
  assert(validateStudyItemName("数学😀", out, mockGlyphCheck) == StudyNameError::UnsupportedChar);
  assert(validateStudyItemName("\xFF\xFE", out, mockGlyphCheck) == StudyNameError::InvalidUtf8);

  // JSON 往返与默认 16 项校验（第 1 项临床医学，其余 15 项为其他）
  const auto defs = defaultStudyItems();
  assert(tStudyItemCount == 16);
  assert(std::strcmp(defs.items[0].text, "临床医学") == 0);
  for (size_t i = 1; i < tStudyItemCount; ++i) {
    assert(std::strcmp(defs.items[i].text, "其他") == 0);
  }
  char buf[1024];
  assert(formatStudyItemsJson(defs, buf, sizeof(buf)));
  StudyItems decoded{};
  size_t bad = 99;
  StudyNameError err = StudyNameError::Empty;
  assert(parseStudyItemsJson(buf, std::strlen(buf), decoded, &bad, &err, mockGlyphCheck));
  for (size_t i = 0; i < tStudyItemCount; ++i) {
    assert(std::strcmp(decoded.items[i].text, defs.items[i].text) == 0);
  }

  // 拦截第 10 项超长
  const char *bad_json =
      "{\"items\":[\"临床医学\",\"其他\",\"其他\",\"其他\",\"其他\",\"其他\",\"其他\",\"其他\","
      "\"其他\",\"七个中文字符超\",\"其他\",\"其他\",\"其他\",\"其他\",\"其他\",\"其他\"]}";
  assert(!parseStudyItemsJson(bad_json, std::strlen(bad_json), decoded, &bad, &err, mockGlyphCheck));
  assert(bad == 9);
  assert(err == StudyNameError::TooLong);
}

void testHttpRouteOrder() {
  std::ifstream in("main/modules/time_sync/time_sync_service.cpp");
  assert(in.is_open());
  std::ostringstream ss;
  ss << in.rdbuf();
  const std::string src = ss.str();
  const auto p_sync = src.find("\"/api/sync_time\"");
  const auto p_get = src.find("\"/api/study_items\", HTTP_GET");
  const auto p_post = src.find("\"/api/study_items\", HTTP_POST");
  const auto p_fin = src.find("\"/api/finish\"");
  const auto p_wild = src.find("\"/*\", HTTP_GET");
  assert(p_sync != std::string::npos && p_get != std::string::npos &&
         p_post != std::string::npos && p_fin != std::string::npos && p_wild != std::string::npos);
  assert(p_sync < p_wild && p_get < p_wild && p_post < p_wild && p_fin < p_wild);
}

}

int main() {
  testPomodoroTimer();
  testStudyDayAndSplit();
  testNameValidationAndJson();
  testHttpRouteOrder();
  std::printf("stage9_core tests passed\n");
  return 0;
}
