#pragma once

#include "esp_http_server.h"

namespace t_lucky {

// 由同一管理任务启动、注册和停止。user_ctx 至少存活到 stop 成功返回。
class HttpServer {
public:
  HttpServer() = default;
  HttpServer(const HttpServer &) = delete;
  HttpServer &operator=(const HttpServer &) = delete;

  esp_err_t start();
  esp_err_t registerHandler(const char *uri, httpd_method_t method,
                            esp_err_t (*handler)(httpd_req_t *), void *context);
  esp_err_t stop();

private:
  httpd_handle_t handle_ = nullptr;
};

}
