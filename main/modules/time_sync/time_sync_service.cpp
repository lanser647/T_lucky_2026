// Portal workflow inspired by Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified for T_lucky: phone-only sync, strict readback and serialized cleanup.
#include "modules/time_sync/time_sync_service.hpp"

#include <cstdio>
#include <cstring>

#include "modules/log/log.hpp"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "modules/time/time_service.hpp"

namespace t_lucky {
namespace {

using State = TimeSyncState;
constexpr const char *tTag = "TL:TimeSync";
constexpr int64_t tTimeoutUs = 180LL * 1000000;
constexpr uint32_t tReplyGraceMs = 800;
constexpr uint32_t tStackBytes = 7168;
constexpr UBaseType_t tPriority = 4;
extern const char tPage[] asm("_binary_time_sync_html_start");

esp_err_t reply(httpd_req_t *request, const char *status, const char *body) {
  httpd_resp_set_status(request, status);
  httpd_resp_set_type(request, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  const auto sent = httpd_resp_sendstr(request, body);
  if (sent != ESP_OK) {
    TL_LOGE("HTTP %s send failed: %s", status, esp_err_to_name(sent));
  }
  return sent;
}

esp_err_t readTimestamp(httpd_req_t *request, time_t &epoch_s) {
  // 1. 2024 至 2099 的 Unix 秒恰好十位。拒绝跨站普通表单和超长正文
  char body[10];
  char marker[2]{};
  if (request->content_len != sizeof(body) ||
      httpd_req_get_hdr_value_str(request, "X-Time-Sync", marker, sizeof(marker)) != ESP_OK ||
      std::strcmp(marker, "1") != 0) {
    return ESP_ERR_INVALID_ARG;
  }

  // 2. 分段读满，不接受断开、超时以及缺失字节
  const auto start_us = esp_timer_get_time();
  size_t offset = 0;
  while (offset < sizeof(body)) {
    const int count = httpd_req_recv(request, body + offset, sizeof(body) - offset);
    if (count == HTTPD_SOCK_ERR_TIMEOUT || esp_timer_get_time() - start_us > 3000000) {
      return ESP_ERR_TIMEOUT;
    }
    if (count <= 0) {
      return ESP_FAIL;
    }
    offset += count;
  }

  // 3. 逐字节解析，无符号位、空格、小数或嵌入的 NUL
  static_assert(sizeof(time_t) >= 8);
  epoch_s = 0;
  for (const char digit : body) {
    if (digit < '0' || digit > '9') {
      return ESP_ERR_INVALID_ARG;
    }
    epoch_s = epoch_s * 10 + (digit - '0');
  }
  return ESP_OK;
}

}

const char *stateName(TimeSyncState state) {
  switch (state) {
    case State::Idle: return "Idle";
    case State::Starting: return "Starting";
    case State::Waiting: return "Waiting";
    case State::Syncing: return "Syncing";
    case State::Stopping: return "Stopping";
    case State::Success: return "Success";
    case State::Failed: return "Failed";
    case State::Timeout: return "Timeout";
    case State::Cancelled: return "Cancelled";
    case State::CleanupFailed: return "CleanupFailed";
  }
  return "Unknown";
}

TimeSyncService &TimeSyncService::instance() {
  static TimeSyncService service;
  return service;
}

TimeSyncState TimeSyncService::status() const {
  std::lock_guard lock(mutex_);
  return state_;
}

void TimeSyncService::start() {
  // 1. 在创建任务前占用会话，收尾期间禁止重入
  {
    std::lock_guard lock(mutex_);
    const auto state = state_;
    if (state == State::Starting || state == State::Waiting ||
        state == State::Syncing || state == State::Stopping) {
      return;
    }
    state_ = State::Starting;
    result_ = State::Idle;
  }

  // 2. 不保存一次性任务的句柄，单例的寿命覆盖任务和 HTTP 回调
  TL_LOGI("Start requested, state=Starting");
  TL_LOGD("Creating time_sync, stack=%u priority=%u", unsigned(tStackBytes), unsigned(tPriority));
  if (xTaskCreate(timeSyncTask, "time_sync", tStackBytes, this, tPriority, nullptr) != pdPASS) {
    TL_LOGE("Cannot create time_sync");
    std::lock_guard lock(mutex_);
    state_ = State::Failed;
  }
}

void TimeSyncService::cancel() {
  {
    std::lock_guard lock(mutex_);
    if (state_ != State::Starting && state_ != State::Waiting) {
      return;
    }
    result_ = State::Cancelled;
    state_ = State::Stopping;
  }
  TL_LOGI("Cancel requested, state=Stopping");
}

void TimeSyncService::timeSyncTask(void *context) {
  // 先让 runSession 返回并析构局部对象，再自删任务。
  static_cast<TimeSyncService *>(context)->runSession();
  vTaskDelete(nullptr);
}

void TimeSyncService::runSession() {
  // 1. 单一任务负责本次会话和所有退出路径
  TL_LOGI("Session started");
  const auto result = runPortal();

  // 2. 先关闭提交入口，再在锁外停止网络
  {
    std::lock_guard lock(mutex_);
    state_ = State::Stopping;
  }
  TL_LOGI("Closing portal, result=%s", stateName(result));
  const bool closed = stopPortal();

  // 3. 保留终态直到用户再次启动，任务退出后 UI 仍可读取
  const auto final_state = closed ? result : State::CleanupFailed;
  TL_LOGI("Session finished, result=%s closed=%s, time_sync exiting",
          stateName(final_state), closed ? "true" : "false");
  std::lock_guard lock(mutex_);
  state_ = final_state;
}

TimeSyncState TimeSyncService::runPortal() {
  // 1. 上轮若遇到停止错误，必须先清理旧句柄再接受新请求
  if (!stopPortal()) {
    return State::Failed;
  }
  if (status() != State::Starting) {
    return State::Cancelled;
  }

  // 2. 启动临时网络，所有路由就绪后才显示二维码
  const auto error = startPortal();
  if (error != ESP_OK) {
    TL_LOGE("Portal startup failed: %s", esp_err_to_name(error));
    return State::Failed;
  }
  {
    std::lock_guard lock(mutex_);
    if (state_ != State::Starting) {
      return State::Cancelled;
    }
    deadline_us_ = esp_timer_get_time() + tTimeoutUs;
    state_ = State::Waiting;
  }

  // 3. 等待手机提交或用户退出
  TL_LOGI("Portal ready, state=Waiting, timeout=%lld s", static_cast<long long>(tTimeoutUs / 1000000));
  return waitForResult();
}

esp_err_t TimeSyncService::startPortal() {
  // 1. 启动热点，允许用户在启动过程中取消
  const auto result = wifi_.startAp();
  if (result != ESP_OK) {
    return result;
  }
  if (status() != State::Starting) {
    return ESP_OK;
  }

  // 2. 绑定本地 DNS，注册网页和校时路由
  const auto dns_result = dns_.start(WifiService::tApAddress);
  if (dns_result != ESP_OK) {
    return dns_result;
  }
  const auto http_result = http_.start();
  return http_result == ESP_OK ? registerRoutes() : http_result;
}

esp_err_t TimeSyncService::registerRoutes() {
  // 1. 写入路由仅接受 POST
  const auto result = http_.registerHandler("/api/sync_time", HTTP_POST, onTimeRequest, this);
  if (result != ESP_OK) {
    return result;
  }

  // 2. 通配 GET 同时处理门户首页和系统联网探测
  return http_.registerHandler("/*", HTTP_GET, onPageRequest, this);
}

TimeSyncState TimeSyncService::waitForResult() {
  bool dns_ok = true;
  for (;;) {
    // 1. 截止时间只限制提交前的等待，不打断已开始的写入
    State result;
    {
      std::lock_guard lock(mutex_);
      if (state_ == State::Waiting && (!dns_ok || esp_timer_get_time() >= deadline_us_)) {
        state_ = State::Stopping;
        return dns_ok ? State::Timeout : State::Failed;
      }
      result = result_;
    }

    // 2. HTTP 已完成发送尝试，给 TCP 留出传输时间
    if (result != State::Idle) {
      if (result != State::Cancelled) {
        TL_LOGD("Response grace=%u ms", unsigned(tReplyGraceMs));
        vTaskDelay(pdMS_TO_TICKS(tReplyGraceMs));
      }
      return result;
    }

    // 3. 复用本任务处理 DNS。若写入时 DNS 异常，仍等 HTTP 回调结束
    if (dns_ok) {
      dns_ok = dns_.poll();
    } else {
      vTaskDelay(pdMS_TO_TICKS(100));
    }
  }
}

bool TimeSyncService::stopPortal() {
  // 1. 等待 HTTPD 退出后再释放 DNS 和 Wi-Fi，停止失败保留原句柄重试
  for (int attempt = 0; attempt < 3; ++attempt) {
    const auto http_result = http_.stop();
    const auto dns_result = dns_.stop();
    const auto wifi_result = wifi_.stopAp();
    if (http_result == ESP_OK && dns_result == ESP_OK && wifi_result == ESP_OK) {
      return true;
    }
    TL_LOGW("Stop HTTP=%s DNS=%s Wi-Fi=%s", esp_err_to_name(http_result),
            esp_err_to_name(dns_result), esp_err_to_name(wifi_result));
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  // 2. 不把清理异常报告为成功
  return false;
}

esp_err_t TimeSyncService::onPageRequest(httpd_req_t *request) {
  // 1. 仅记录常见探测路径，忽略查询参数及任意私有路径
  constexpr const char *tTag = "TL:HTTP";
  const size_t length = std::strcspn(request->uri, "?#");
  constexpr const char *tPaths[] = {"/", "/generate_204", "/gen_204", "/hotspot-detect.html",
                                    "/library/test/success.html", "/connecttest.txt", "/ncsi.txt"};
  const char *path = "other";
  for (auto *candidate : tPaths) {
    if (std::strlen(candidate) == length && std::strncmp(request->uri, candidate, length) == 0) {
      path = candidate;
      break;
    }
  }
  TL_LOGD("GET %s", path);
  if (request->content_len) {
    TL_LOGW("Unexpected GET body");
    reply(request, "400 Bad Request", "invalid");
    return ESP_FAIL;
  }

  // 2. 系统探测路径重定向到固定地址，保留手动打开根页面的方式
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  if (std::strcmp(request->uri, "/") != 0) {
    char url[32];
    std::snprintf(url, sizeof(url), "http://%s/", WifiService::tApAddress);
    httpd_resp_set_status(request, "302 Found");
    httpd_resp_set_hdr(request, "Location", url);
    const auto sent = httpd_resp_send(request, nullptr, 0);
    if (sent == ESP_OK) {
      TL_LOGD("302 Location=%s", url);
    } else {
      TL_LOGE("Redirect failed: %s", esp_err_to_name(sent));
    }
    return sent;
  }

  // 3. 页面和脚本全部来自固件
  httpd_resp_set_type(request, "text/html; charset=utf-8");
  const auto sent = httpd_resp_sendstr(request, tPage);
  if (sent == ESP_OK) {
    TL_LOGI("Portal page sent");
  } else {
    TL_LOGE("Page send failed: %s", esp_err_to_name(sent));
  }
  return sent;
}

bool TimeSyncService::beginSync() {
  std::lock_guard lock(mutex_);
  if (state_ != State::Waiting || esp_timer_get_time() >= deadline_us_) {
    return false;
  }
  state_ = State::Syncing;
  return true;
}

void TimeSyncService::finishSync(TimeSyncState result) {
  std::lock_guard lock(mutex_);
  result_ = result;
  state_ = State::Stopping;
}

esp_err_t TimeSyncService::onTimeRequest(httpd_req_t *request) {
  // 1. 在 HTTPD 任务内读取本次请求，错误时关闭连接，避免继续排空长请求体
  constexpr const char *tTag = "TL:HTTP";
  TL_LOGI("POST /api/sync_time");
  TL_LOGD("Request length=%zu", request->content_len);
  auto &service = *static_cast<TimeSyncService *>(request->user_ctx);
  time_t epoch_s{};
  const auto error = readTimestamp(request, epoch_s);
  if (error != ESP_OK) {
    TL_LOGW("Invalid sync request: %s", esp_err_to_name(error));
    if (error == ESP_ERR_TIMEOUT) {
      reply(request, "408 Request Timeout", "timeout");
    } else if (error == ESP_ERR_INVALID_ARG) {
      reply(request, "400 Bad Request", "invalid");
    }
    return ESP_FAIL;
  }

  // 2. 在取得提交资格前拒绝超出 RTC 年份的时间
  if (!TimeService::instance().isSupported(epoch_s)) {
    TL_LOGW("Timestamp outside supported dates or timezone unavailable");
    return reply(request, "400 Bad Request", "invalid");
  }
  TL_LOGD("Unix seconds=%lld", static_cast<long long>(epoch_s));
  if (!service.beginSync()) {
    TL_LOGW("Expired or duplicate submission");
    return reply(request, "409 Conflict", "closed");
  }

  // 3. 不持会话锁写时钟，成功和失败都先向手机回复
  TL_LOGI("Sync accepted, state=Syncing");
  const bool saved = TimeService::instance().setTime(epoch_s) == ESP_OK;
  const auto sent = saved ? reply(request, "200 OK", "ok")
                          : reply(request, "500 Internal Server Error", "clock");
  if (sent == ESP_OK) {
    TL_LOGI("Sync response sent, status=%d", saved ? 200 : 500);
  }

  // 4. 通知管理任务收尾，HTTP 回调不能等待自身退出
  service.finishSync(saved ? State::Success : State::Failed);
  return sent;
}

}
