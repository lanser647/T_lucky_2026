#pragma once

#include <atomic>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"

namespace t_lucky {

// 单一所有者串行启动和关闭。即使只完成部分启动，也需要调用 stopAp。
class WifiService {
public:
  static constexpr char tApSsid[] = "T_lucky_v1.0";
  static constexpr const char *tApAddress = "192.168.4.1";
  WifiService() = default;
  WifiService(const WifiService &) = delete;
  WifiService &operator=(const WifiService &) = delete;

  esp_err_t startAp();
  esp_err_t stopAp();

private:
  esp_err_t prepareNetwork();
  esp_err_t configureAp();
  static void onNetworkEvent(void *context, esp_event_base_t base, int32_t id, void *data);
  esp_err_t unregisterEvents();
  esp_err_t waitForAddress();

  bool network_ready_ = false;
  bool initialized_ = false;
  bool started_ = false;
  esp_netif_t *ap_ = nullptr;
  esp_event_handler_instance_t wifi_handler_ = nullptr;
  esp_event_handler_instance_t ip_handler_ = nullptr;
  unsigned clients_ = 0; // 仅默认事件循环读写
  std::atomic<bool> stop_seen_{false};
};

}
