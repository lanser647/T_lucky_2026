#include "apps/pomodoro/study_logic.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace t_lucky {
namespace {

constexpr int64_t tBeijingShiftS = 8LL * 3600;
constexpr int64_t tDayBoundaryS = 4LL * 3600;
constexpr int64_t tStudyShiftS = tBeijingShiftS - tDayBoundaryS; // UTC+4 即北京 04:00 起点
constexpr int64_t tSecondsPerDay = 86400;

bool isAsciiSpace(char ch) {
  return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

// 解码一个 UTF-8 码点并拒绝过长编码和代理区。
bool decodeUtf8(const char *s, size_t len, size_t &pos, uint32_t &cp) {
  if (pos >= len) return false;
  const uint8_t b0 = static_cast<uint8_t>(s[pos]);
  if (b0 < 0x80) {
    cp = b0;
    pos += 1;
    return true;
  }
  size_t need = 0;
  uint32_t min_cp = 0;
  if ((b0 & 0xE0) == 0xC0) {
    cp = b0 & 0x1F;
    need = 2;
    min_cp = 0x80;
  } else if ((b0 & 0xF0) == 0xE0) {
    cp = b0 & 0x0F;
    need = 3;
    min_cp = 0x800;
  } else if ((b0 & 0xF8) == 0xF0) {
    cp = b0 & 0x07;
    need = 4;
    min_cp = 0x10000;
  } else {
    return false;
  }
  if (pos + need > len) return false;
  for (size_t i = 1; i < need; ++i) {
    const uint8_t bx = static_cast<uint8_t>(s[pos + i]);
    if ((bx & 0xC0) != 0x80) return false;
    cp = (cp << 6) | (bx & 0x3F);
  }
  if (cp < min_cp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    return false;
  }
  pos += need;
  return true;
}

bool appendUtf8(uint32_t cp, char *dst, size_t &len, size_t cap) {
  if (cp < 0x80) {
    if (len + 1 >= cap) return false;
    dst[len++] = static_cast<char>(cp);
  } else if (cp < 0x800) {
    if (len + 2 >= cap) return false;
    dst[len++] = static_cast<char>(0xC0 | (cp >> 6));
    dst[len++] = static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    if (len + 3 >= cap) return false;
    dst[len++] = static_cast<char>(0xE0 | (cp >> 12));
    dst[len++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    dst[len++] = static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp <= 0x10FFFF) {
    if (len + 4 >= cap) return false;
    dst[len++] = static_cast<char>(0xF0 | (cp >> 18));
    dst[len++] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    dst[len++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    dst[len++] = static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    return false;
  }
  return true;
}

int hexDigit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

bool parseHex4(const char *s, size_t len, size_t &pos, uint16_t &out) {
  if (pos + 4 > len) return false;
  uint16_t v = 0;
  for (int i = 0; i < 4; ++i) {
    const int d = hexDigit(s[pos + i]);
    if (d < 0) return false;
    v = static_cast<uint16_t>((v << 4) | d);
  }
  pos += 4;
  out = v;
  return true;
}

void skipWs(const char *s, size_t len, size_t &pos) {
  while (pos < len && isAsciiSpace(s[pos])) ++pos;
}

bool parseJsonString(const char *s, size_t len, size_t &pos, char *dst, size_t cap) {
  if (pos >= len || s[pos] != '"') return false;
  ++pos;
  size_t out_len = 0;
  while (pos < len) {
    const char ch = s[pos++];
    if (ch == '"') {
      dst[out_len] = '\0';
      return true;
    }
    if (static_cast<uint8_t>(ch) < 0x20) return false;
    if (ch != '\\') {
      if (out_len + 1 >= cap) return false;
      dst[out_len++] = ch;
      continue;
    }
    if (pos >= len) return false;
    const char esc = s[pos++];
    if (esc == '"' || esc == '\\' || esc == '/') {
      if (out_len + 1 >= cap) return false;
      dst[out_len++] = esc;
    } else if (esc == 'u') {
      uint16_t code = 0;
      if (!parseHex4(s, len, pos, code)) return false;
      uint32_t cp = code;
      if (code >= 0xD800 && code <= 0xDBFF) {
        if (pos + 2 > len || s[pos] != '\\' || s[pos + 1] != 'u') return false;
        pos += 2;
        uint16_t low = 0;
        if (!parseHex4(s, len, pos, low) || low < 0xDC00 || low > 0xDFFF) return false;
        cp = 0x10000U + ((uint32_t(code - 0xD800) << 10) | uint32_t(low - 0xDC00));
      } else if (code >= 0xDC00 && code <= 0xDFFF) {
        return false;
      }
      if (!appendUtf8(cp, dst, out_len, cap)) return false;
    } else {
      return false;
    }
  }
  return false;
}

}

StudyItems defaultStudyItems() {
  StudyItems result{};
  for (size_t i = 0; i < tStudyItemCount; ++i) {
    std::snprintf(result.items[i].text, tStudyItemNameBytes, "%s", tDefaultStudyItems[i]);
  }
  return result;
}

uint32_t studyDayKeyFromUtc(time_t utc_epoch_s) {
  if (utc_epoch_s <= 0) return 0;
  // Howard Hinnant civil-from-days：零时区/库依赖，将 UTC+4 纪元日直接转为 YYYYMMDD。
  const int64_t shifted = static_cast<int64_t>(utc_epoch_s) + tStudyShiftS;
  const int64_t z = (shifted / tSecondsPerDay) + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const uint32_t doe = static_cast<uint32_t>(z - era * 146097);
  const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t y = static_cast<int64_t>(yoe) + era * 400;
  const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const uint32_t mp = (5 * doy + 2) / 153;
  const uint32_t d = doy - (153 * mp + 2) / 5 + 1;
  const uint32_t m = mp + (mp < 10 ? 3 : -9);
  const int64_t year = y + (m <= 2 ? 1 : 0);
  if (year < 2000 || year > 2099) return 0;
  return static_cast<uint32_t>(year) * 10000U + m * 100U + d;
}

uint32_t secondsSinceStudyDayStart(time_t utc_epoch_s) {
  if (utc_epoch_s <= 0) return 0;
  const int64_t shifted = static_cast<int64_t>(utc_epoch_s) + tStudyShiftS;
  return static_cast<uint32_t>(shifted % tSecondsPerDay);
}

bool syncStudyDay(DailyStudyStats &stats, time_t utc_epoch_s, bool time_valid) {
  if (!time_valid) return false;
  const uint32_t today = studyDayKeyFromUtc(utc_epoch_s);
  if (today == 0) return false;

  // 1. 从未校时转为已校时时，原地绑定学习日而不误清零
  if (stats.day_key == 0) {
    stats.day_key = today;
    return true;
  }

  // 2. 仅当学习日严格推进到新一天时清零重置
  if (today > stats.day_key) {
    stats.day_key = today;
    for (auto &duration : stats.durations_s) {
      duration = 0;
    }
    return true;
  }
  return false;
}

uint32_t recordStudySegment(DailyStudyStats &stats, uint8_t item_id, uint32_t duration_s,
                            time_t utc_epoch_s, bool time_valid) {
  // 1. 先检查并同步学习日，再校验项目编号与有效时长
  syncStudyDay(stats, utc_epoch_s, time_valid);
  if (item_id >= tStudyItemCount || duration_s == 0) {
    return 0;
  }

  // 2. 有效时间下若本段跨越凌晨 04:00，仅将 04:00 之后的时段记入新学习日
  uint32_t credited = duration_s;
  if (time_valid && stats.day_key != 0) {
    const uint32_t since_start = secondsSinceStudyDayStart(utc_epoch_s);
    credited = std::min(duration_s, since_start);
  }
  stats.durations_s[item_id] += credited;
  return credited;
}

StudyNameError validateStudyItemName(const char *input, StudyItemName &out,
                                     StudyGlyphCheck has_glyph) {
  if (!input) return StudyNameError::Empty;

  // 1. 去除首尾空白，拒绝空名称
  size_t start = 0;
  size_t end = std::strlen(input);
  while (start < end && isAsciiSpace(input[start])) ++start;
  while (end > start && isAsciiSpace(input[end - 1])) --end;
  if (start == end) return StudyNameError::Empty;

  // 2. 逐码点校验 UTF-8、控制字符、字库覆盖与显示宽度（<=12）
  const char *trimmed = input + start;
  const size_t len = end - start;
  int width = 0;
  size_t pos = 0;
  while (pos < len) {
    uint32_t cp = 0;
    if (!decodeUtf8(trimmed, len, pos, cp)) {
      return StudyNameError::InvalidUtf8;
    }
    if (cp < 0x20 || cp == 0x7F) {
      return StudyNameError::UnsupportedChar;
    }
    const int char_width = (cp <= 0x7E) ? 1 : 2;
    width += char_width;
    if (width > tStudyItemMaxWidth) {
      return StudyNameError::TooLong;
    }
    if (has_glyph && !has_glyph(cp)) {
      return StudyNameError::UnsupportedChar;
    }
  }
  if (len >= tStudyItemNameBytes) {
    return StudyNameError::TooLong;
  }

  // 3. 写入定长结果缓冲
  std::memset(out.text, 0, sizeof(out.text));
  std::memcpy(out.text, trimmed, len);
  return StudyNameError::Ok;
}

bool formatStudyItemsJson(const StudyItems &items, char *out, size_t capacity) {
  if (!out || capacity < 16) return false;
  size_t pos = 0;
  auto push = [&](char ch) -> bool {
    if (pos + 1 >= capacity) return false;
    out[pos++] = ch;
    return true;
  };
  auto pushStr = [&](const char *s) -> bool {
    while (*s) {
      if (!push(*s++)) return false;
    }
    return true;
  };

  if (!pushStr("{\"items\":[")) return false;
  for (size_t i = 0; i < tStudyItemCount; ++i) {
    if (i > 0 && !push(',')) return false;
    if (!push('"')) return false;
    for (const char *p = items.items[i].text; *p; ++p) {
      if (*p == '"' || *p == '\\') {
        if (!push('\\')) return false;
      }
      if (!push(*p)) return false;
    }
    if (!push('"')) return false;
  }
  if (!pushStr("]}")) return false;
  out[pos] = '\0';
  return true;
}

bool parseStudyItemsJson(const char *json, size_t length, StudyItems &out,
                         size_t *failed_index, StudyNameError *error,
                         StudyGlyphCheck has_glyph) {
  if (failed_index) *failed_index = 0;
  if (error) *error = StudyNameError::InvalidUtf8;
  if (!json || length == 0) return false;

  // 1. 解析顶层对象中的 "items":[ ... ] 数组
  size_t pos = 0;
  skipWs(json, length, pos);
  if (pos >= length || json[pos++] != '{') return false;
  skipWs(json, length, pos);

  char key[16];
  if (!parseJsonString(json, length, pos, key, sizeof(key)) || std::strcmp(key, "items") != 0) {
    return false;
  }
  skipWs(json, length, pos);
  if (pos >= length || json[pos++] != ':') return false;
  skipWs(json, length, pos);
  if (pos >= length || json[pos++] != '[') return false;

  // 2. 严格读取 8 个学习项字符串并逐项校验
  StudyItems parsed{};
  char raw[96];
  for (size_t i = 0; i < tStudyItemCount; ++i) {
    skipWs(json, length, pos);
    if (!parseJsonString(json, length, pos, raw, sizeof(raw))) {
      if (failed_index) *failed_index = i;
      return false;
    }
    const auto status = validateStudyItemName(raw, parsed.items[i], has_glyph);
    if (status != StudyNameError::Ok) {
      if (failed_index) *failed_index = i;
      if (error) *error = status;
      return false;
    }
    skipWs(json, length, pos);
    if (i + 1 < tStudyItemCount) {
      if (pos >= length || json[pos++] != ',') return false;
    }
  }

  // 3. 确认数组与对象闭合，不接受多余条目或尾随垃圾
  if (pos >= length || json[pos++] != ']') return false;
  skipWs(json, length, pos);
  if (pos >= length || json[pos++] != '}') return false;
  skipWs(json, length, pos);
  if (pos != length) return false;

  out = parsed;
  if (error) *error = StudyNameError::Ok;
  return true;
}

}
