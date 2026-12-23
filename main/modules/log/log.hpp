#pragma once

#include <cstdio>

#include "esp_log.h"

namespace t_lucky {

void log_init();

}

// IDF 6.1 的 esp_log 没有 printf 属性。死分支只做格式检查，实参仅在原生日志中求值。
#define TL_LOG_IMPL(write_log, format, ...)                                      \
  do {                                                                           \
    if (false) {                                                                 \
      std::printf(format, ##__VA_ARGS__);                                        \
    }                                                                            \
    write_log(tTag, "[%s:%04d](%s) " format, __FILE_NAME__, __LINE__, __func__,  \
              ##__VA_ARGS__);                                                    \
  } while (0)

#define TL_LOGE(...) TL_LOG_IMPL(ESP_LOGE, __VA_ARGS__)
#define TL_LOGW(...) TL_LOG_IMPL(ESP_LOGW, __VA_ARGS__)
#define TL_LOGI(...) TL_LOG_IMPL(ESP_LOGI, __VA_ARGS__)
#define TL_LOGD(...) TL_LOG_IMPL(ESP_LOGD, __VA_ARGS__)
#define TL_LOGV(...) TL_LOG_IMPL(ESP_LOGV, __VA_ARGS__)
