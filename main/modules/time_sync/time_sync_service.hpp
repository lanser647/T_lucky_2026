#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "modules/http/http_server.hpp"
#include "modules/time_sync/captive_dns.hpp"
#include "modules/wifi/wifi_service.hpp"

namespace t_lucky {

enum class TimeSyncState {
  Idle, Starting, Waiting, Syncing, Stopping, Success, Failed, Timeout, Cancelled, CleanupFailed
};

const char *stateName(TimeSyncState state);

class TimeSyncService {
public:
  static TimeSyncService &instance();
  // 只提交请求，是否可扫码由 status() 判断。已进入 Syncing 的写入不能撤销。
  void start();
  void cancel();
  TimeSyncState status() const;
  uint32_t timeSyncSeq() const { return time_sync_seq_.load(std::memory_order_relaxed); }
  uint32_t studyItemsSeq() const { return study_items_seq_.load(std::memory_order_relaxed); }

private:
  TimeSyncService() = default;
  static void timeSyncTask(void *context);
  void runSession();
  TimeSyncState runPortal();
  esp_err_t startPortal();
  esp_err_t registerRoutes();
  TimeSyncState waitForResult();
  bool stopPortal();

  static esp_err_t onPageRequest(httpd_req_t *request);
  static esp_err_t onTimeRequest(httpd_req_t *request);
  static esp_err_t onStudyItemsGet(httpd_req_t *request);
  static esp_err_t onStudyItemsPost(httpd_req_t *request);
  static esp_err_t onFinishRequest(httpd_req_t *request);
  bool beginSync();
  void resumeWaiting(bool extend_deadline);
  bool isSessionOpen() const;
  void extendDeadline();
  void finishSync(TimeSyncState result);

  mutable std::mutex mutex_;
  TimeSyncState state_ = TimeSyncState::Idle;
  TimeSyncState result_ = TimeSyncState::Idle;
  int64_t deadline_us_ = 0;
  std::atomic<uint32_t> time_sync_seq_{0};
  std::atomic<uint32_t> study_items_seq_{0};

  WifiService wifi_;
  CaptiveDns dns_;
  HttpServer http_;
};

}
