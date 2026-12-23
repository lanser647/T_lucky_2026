#pragma once

#include <cstdint>

#include "esp_err.h"

namespace t_lucky {

// 在校时任务中处理单个 DNS 查询，等待间隙交回会话控制权。
class CaptiveDns {
public:
  esp_err_t start(const char *address);
  bool poll();
  esp_err_t stop();

private:
  bool allowLog(bool warning);

  int64_t window_us_ = 0;
  unsigned queries_ = 0;
  unsigned warnings_ = 0;
  int socket_ = -1;
  uint32_t address_ = 0;
};

}
