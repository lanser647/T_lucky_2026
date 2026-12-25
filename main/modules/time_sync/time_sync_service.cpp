// Portal workflow inspired by Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified for T_lucky: phone-only setup (time sync + study items), strict readback and serialized cleanup.
#include "modules/time_sync/time_sync_service.hpp"

#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#include "apps/pomodoro/study_service.hpp"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "modules/log/log.hpp"
#include "modules/time/time_service.hpp"

namespace t_lucky {
namespace {

using State = TimeSyncState;
constexpr const char *tTag = "TL:TimeSync";
constexpr int64_t tTimeoutUs = 180LL * 1000000;
constexpr uint32_t tReplyGraceMs = 800;
constexpr uint32_t tStackBytes = 7168;
constexpr UBaseType_t tPriority = 4;
constexpr size_t tMaxStudyBodyBytes = 2048;
extern const char tPage[] asm("_binary_time_sync_html_start");

esp_err_t replyWithType(httpd_req_t *request, const char *status, const char *type, const char *body) {
  httpd_resp_set_status(request, status);
  httpd_resp_set_type(request, type);
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  const auto sent = httpd_resp_sendstr(request, body);
  if (sent != ESP_OK) {
    TL_LOGE("HTTP %s send failed: %s", status, esp_err_to_name(sent));
  }
  return sent;
}

esp_err_t reply(httpd_req_t *request, const char *status, const char *body) {
  return replyWithType(request, status, "text/plain; charset=utf-8", body);
}

bool hasHeaderMarker(httpd_req_t *request, const char *name) {
  char marker[2]{};
  return httpd_req_get_hdr_value_str(request, name, marker, sizeof(marker)) == ESP_OK &&
         std::strcmp(marker, "1") == 0;
}

esp_err_t readExactBody(httpd_req_t *request, char *buffer, size_t length) {
  const auto start_us = esp_timer_get_time();
  size_t offset = 0;
  while (offset < length) {
    const int count = httpd_req_recv(request, buffer + offset, length - offset);
    if (count == HTTPD_SOCK_ERR_TIMEOUT || esp_timer_get_time() - start_us > 3000000) {
      return ESP_ERR_TIMEOUT;
    }
    if (count <= 0) {
      return ESP_FAIL;
    }
    offset += static_cast<size_t>(count);
  }
  return ESP_OK;
}

esp_err_t readTimestamp(httpd_req_t *request, time_t &epoch_s) {
  // 1. 2024 至 2099 的 Unix 秒恰好十位。拒绝跨站普通表单和超长正文
  char body[10];
  if (request->content_len != sizeof(body) ||
      (!hasHeaderMarker(request, "X-Time-Sync") && !hasHeaderMarker(request, "X-T-Lucky"))) {
    return ESP_ERR_INVALID_ARG;
  }

  // 2. 分段读满，不接受断开、超时以及缺失字节
  const auto read_err = readExactBody(request, body, sizeof(body));
  if (read_err != ESP_OK) {
    return read_err;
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
    if (state_ == State::Starting || state_ == State::Waiting) {
      result_ = State::Cancelled;
      state_ = State::Stopping;
    } else if (state_ == State::Syncing) {
      result_ = State::Cancelled;
    } else {
      return;
    }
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

  // 2. 绑定本地 DNS，注册网页和接口路由
  const auto dns_result = dns_.start(WifiService::tApAddress);
  if (dns_result != ESP_OK) {
    return dns_result;
  }
  const auto http_result = http_.start();
  return http_result == ESP_OK ? registerRoutes() : http_result;
}

esp_err_t TimeSyncService::registerRoutes() {
  // 1. 所有精确 /api/* 路由必须注册在通配 GET /* 之前
  esp_err_t result = http_.registerHandler("/api/sync_time", HTTP_POST, onTimeRequest, this);
  if (result == ESP_OK) {
    result = http_.registerHandler("/api/study_items", HTTP_GET, onStudyItemsGet, this);
  }
  if (result == ESP_OK) {
    result = http_.registerHandler("/api/study_items", HTTP_POST, onStudyItemsPost, this);
  }
  if (result == ESP_OK) {
    result = http_.registerHandler("/api/finish", HTTP_POST, onFinishRequest, this);
  }
  if (result != ESP_OK) {
    return result;
  }

  // 2. 通配 GET 同时处理门户首页和系统联网探测
  return http_.registerHandler("/*", HTTP_GET, onPageRequest, this);
}

TimeSyncState TimeSyncService::waitForResult() {
  bool dns_ok = true;
  for (;;) {
    // 1. 截止时间只限制空闲等待，不打断已开始的写入
    State result;
    {
      std::lock_guard lock(mutex_);
      if (state_ == State::Waiting && (!dns_ok || esp_timer_get_time() >= deadline_us_)) {
        state_ = State::Stopping;
        return dns_ok ? State::Timeout : State::Failed;
      }
      result = (state_ == State::Stopping) ? result_ : State::Idle;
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

void TimeSyncService::resumeWaiting(bool extend_deadline) {
  std::lock_guard lock(mutex_);
  if (state_ != State::Syncing) {
    return;
  }
  if (result_ != State::Idle) {
    state_ = State::Stopping;
    return;
  }
  if (extend_deadline) {
    deadline_us_ = esp_timer_get_time() + tTimeoutUs;
  }
  state_ = State::Waiting;
}

bool TimeSyncService::isSessionOpen() const {
  std::lock_guard lock(mutex_);
  return (state_ == State::Waiting || state_ == State::Syncing) &&
         esp_timer_get_time() < deadline_us_;
}

void TimeSyncService::extendDeadline() {
  std::lock_guard lock(mutex_);
  if (state_ == State::Waiting || state_ == State::Syncing) {
    deadline_us_ = esp_timer_get_time() + tTimeoutUs;
  }
}

void TimeSyncService::finishSync(TimeSyncState result) {
  std::lock_guard lock(mutex_);
  result_ = result;
  state_ = State::Stopping;
}

esp_err_t TimeSyncService::onTimeRequest(httpd_req_t *request) {
  // 1. 在 HTTPD 任务内读取时间戳，错误时关闭连接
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
  if (!service.beginSync()) {
    TL_LOGW("Expired or busy submission");
    return reply(request, "409 Conflict", "closed");
  }

  // 3. 写入时钟并同步学习日，成功后顺延 180s 超时且不关闭热点
  TL_LOGI("Sync accepted, state=Syncing");
  const bool saved = TimeService::instance().setTime(epoch_s) == ESP_OK;
  if (saved) {
    StudyService::instance().syncDay();
    service.time_sync_seq_.fetch_add(1, std::memory_order_relaxed);
  }
  const auto sent = saved ? reply(request, "200 OK", "ok")
                          : reply(request, "500 Internal Server Error", "clock");
  if (sent == ESP_OK) {
    TL_LOGI("Sync response sent, status=%d", saved ? 200 : 500);
  }
  service.resumeWaiting(saved);
  return sent;
}

esp_err_t TimeSyncService::onStudyItemsGet(httpd_req_t *request) {
  // 1. 仅在会话存活时返回当前 8 个学习项目
  constexpr const char *tTag = "TL:HTTP";
  TL_LOGI("GET /api/study_items");
  auto &service = *static_cast<TimeSyncService *>(request->user_ctx);
  if (request->content_len) {
    return reply(request, "400 Bad Request", "invalid");
  }
  if (!service.isSessionOpen()) {
    return reply(request, "409 Conflict", "closed");
  }

  // 2. 序列化为 JSON 返回手机端表单
  char json[1024];
  if (!formatStudyItemsJson(StudyService::instance().items(), json, sizeof(json))) {
    return reply(request, "500 Internal Server Error", "format");
  }
  return replyWithType(request, "200 OK", "application/json; charset=utf-8", json);
}

esp_err_t TimeSyncService::onStudyItemsPost(httpd_req_t *request) {
  // 1. 校验自定义请求头与正文长度，防止跨站表单或超长请求
  constexpr const char *tTag = "TL:HTTP";
  TL_LOGI("POST /api/study_items");
  auto &service = *static_cast<TimeSyncService *>(request->user_ctx);
  if (!hasHeaderMarker(request, "X-T-Lucky") ||
      request->content_len == 0 || request->content_len > tMaxStudyBodyBytes) {
    reply(request, "400 Bad Request", "请求格式或长度无效");
    return ESP_FAIL;
  }
  if (!service.isSessionOpen()) {
    return reply(request, "409 Conflict", "closed");
  }

  // 2. 在堆上按需申请正文缓冲，避免 2 KiB 大数组占用 HTTPD 任务栈
  std::unique_ptr<char[]> body(new (std::nothrow) char[request->content_len + 1]);
  if (!body) {
    TL_LOGE("Out of memory reading study items (%zu B)", request->content_len);
    reply(request, "500 Internal Server Error", "memory");
    return ESP_FAIL;
  }
  const auto read_err = readExactBody(request, body.get(), request->content_len);
  if (read_err != ESP_OK) {
    if (read_err == ESP_ERR_TIMEOUT) {
      reply(request, "408 Request Timeout", "timeout");
    }
    return ESP_FAIL;
  }
  body[request->content_len] = '\0';

  // 3. 校验长度与 GB2312 字库并落盘，成功后顺延 180s 会话超时
  char err_msg[96]{};
  bool storage_error = false;
  if (!StudyService::instance().updateItemsFromJson(body.get(), request->content_len, err_msg,
                                                    sizeof(err_msg), storage_error)) {
    TL_LOGW("Study items rejected: %s", err_msg);
    return reply(request, storage_error ? "500 Internal Server Error" : "400 Bad Request", err_msg);
  }
  service.extendDeadline();
  service.study_items_seq_.fetch_add(1, std::memory_order_relaxed);
  return reply(request, "200 OK", "ok");
}

esp_err_t TimeSyncService::onFinishRequest(httpd_req_t *request) {
  // 1. 校验自定义头后显式结束本次扫码设置会话
  constexpr const char *tTag = "TL:HTTP";
  TL_LOGI("POST /api/finish");
  auto &service = *static_cast<TimeSyncService *>(request->user_ctx);
  if (!hasHeaderMarker(request, "X-T-Lucky") || request->content_len > 16) {
    reply(request, "400 Bad Request", "invalid");
    return ESP_FAIL;
  }
  if (!service.beginSync()) {
    return reply(request, "409 Conflict", "closed");
  }
  const auto sent = reply(request, "200 OK", "ok");
  service.finishSync(State::Success);
  return sent;
}

}
