#include "modules/http/http_server.hpp"

#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:HTTP";

}

esp_err_t HttpServer::start() {
  // 1. 拦截重复启动
  if (handle_) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 限制连接和收发等待，给学习项目保存及 NVS 提交留足调用栈
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 8192;
  config.max_open_sockets = 4;
  config.lru_purge_enable = true;
  config.recv_wait_timeout = 2;
  config.send_wait_timeout = 2;
  config.uri_match_fn = httpd_uri_match_wildcard;
  const auto result = httpd_start(&handle_, &config);
  if (result == ESP_OK) {
    TL_LOGI("HTTP started, port=%u sockets=%u", unsigned(config.server_port), unsigned(config.max_open_sockets));
  } else {
    TL_LOGE("HTTP startup failed: %s", esp_err_to_name(result));
  }
  return result;
}

esp_err_t HttpServer::registerHandler(const char *uri, httpd_method_t method,
                                      esp_err_t (*handler)(httpd_req_t *), void *context) {
  // 1. 只在启动后注册有效路由
  if (!handle_ || !uri || !handler) {
    return ESP_ERR_INVALID_ARG;
  }

  // 2. HTTPD 复制路由描述，回调上下文仍由调用者持有
  httpd_uri_t route{};
  route.uri = uri;
  route.method = method;
  route.handler = handler;
  route.user_ctx = context;
  const auto result = httpd_register_uri_handler(handle_, &route);
  if (result == ESP_OK) {
    TL_LOGI("Registered %s %s", method == HTTP_GET ? "GET" : "POST", uri);
  } else {
    TL_LOGE("Register %s failed: %s", uri, esp_err_to_name(result));
  }
  return result;
}

esp_err_t HttpServer::stop() {
  // 1. 允许清理部分启动的会话
  if (!handle_) {
    return ESP_OK;
  }

  // 2. 必须由 HTTPD 任务之外的调用者等待所有回调退出
  const auto result = httpd_stop(handle_);
  if (result == ESP_OK) {
    handle_ = nullptr;
    TL_LOGI("HTTP stopped");
  }
  return result;
}

}
