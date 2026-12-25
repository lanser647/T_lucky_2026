#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>

namespace t_lucky {

constexpr size_t tStudyItemCount = 16;
constexpr size_t tStudyItemNameBytes = 28;
constexpr int tStudyItemMaxWidth = 12;

constexpr uint32_t tStudyColors[tStudyItemCount] = {
  0xDC91A1, 0x94B3CF, 0x92B8A2, 0xE4B184,
  0xB09BC9, 0xD6BC79, 0x86B8BC, 0xB5A7A9,
  0xCE8B7A, 0x7FA8B8, 0xA9BD86, 0xD79DBB,
  0x9AA0CC, 0xC7A27E, 0x7EB39B, 0xA598A8,
};

constexpr const char *tDefaultStudyItems[tStudyItemCount] = {
  "临床医学", "其他", "其他", "其他",
  "其他", "其他", "其他", "其他",
  "其他", "其他", "其他", "其他",
  "其他", "其他", "其他", "其他",
};

struct StudyItemName {
  char text[tStudyItemNameBytes];
};

struct StudyItems {
  StudyItemName items[tStudyItemCount];
};

struct DailyStudyStats {
  uint32_t day_key = 0;
  uint32_t durations_s[tStudyItemCount]{};
};

enum class StudyNameError : uint8_t {
  Ok = 0,
  Empty,
  InvalidUtf8,
  TooLong,
  UnsupportedChar,
};

using StudyGlyphCheck = bool (*)(uint32_t codepoint);

StudyItems defaultStudyItems();

// 北京时间减 4 小时后的自然日（YYYYMMDD），即当日 04:00 至次日 03:59:59 归属同一学习日。
uint32_t studyDayKeyFromUtc(time_t utc_epoch_s);
uint32_t secondsSinceStudyDayStart(time_t utc_epoch_s);

// 同步学习日：未校时保持不变；day_key=0 首次获得有效时间原地绑定不清零；严格推进则清零。
bool syncStudyDay(DailyStudyStats &stats, time_t utc_epoch_s, bool time_valid);

// 记入一段连续有效专注时长；若在有效时间下跨过凌晨 04:00，自动切日并仅计入 04:00 后部分。
uint32_t recordStudySegment(DailyStudyStats &stats, uint8_t item_id, uint32_t duration_s,
                            time_t utc_epoch_s, bool time_valid);

// 校验并去首尾空白：非空、合法 UTF-8、显示宽度 <= 12（全角 2 / ASCII 1）、字库支持。
StudyNameError validateStudyItemName(const char *input, StudyItemName &out,
                                     StudyGlyphCheck has_glyph = nullptr);

// 编解码 {"items":["...",...]}，严格要求 16 个字符串，无外部 JSON 依赖。
bool formatStudyItemsJson(const StudyItems &items, char *out, size_t capacity);
bool parseStudyItemsJson(const char *json, size_t length, StudyItems &out,
                         size_t *failed_index = nullptr, StudyNameError *error = nullptr,
                         StudyGlyphCheck has_glyph = nullptr);

}
