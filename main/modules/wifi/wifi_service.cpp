// SoftAP lifecycle adapted from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified for T_lucky: on-demand open AP, network events and DHCP checks.
#include "modules/wifi/wifi_service.hpp"

#include <cstring>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Wifi";

const char *reasonName(unsigned reason) {
  switch (reason) {
    case WIFI_REASON_UNSPECIFIED: return "unspecified";
    case WIFI_REASON_AUTH_EXPIRE: return "auth expired";
    case WIFI_REASON_AUTH_LEAVE: return "auth leave";
    case WIFI_REASON_DISASSOC_DUE_TO_INACTIVITY: return "inactive";
    case WIFI_REASON_ASSOC_TOOMANY: return "too many stations";
    case WIFI_REASON_ASSOC_LEAVE: return "assoc leave";
    default: return "other";
  }
}

}

void WifiService::onNetworkEvent(void *context, esp_event_base_t base, int32_t id, void *data) {
  // 1. 只记录本接口的 DHCP 分配事件，不持有事件数据
  auto &service = *static_cast<WifiService *>(context);
  if (base == IP_EVENT) {
    const auto *event = static_cast<const ip_event_assigned_ip_to_client_t *>(data);
    if (event && event->esp_netif == service.ap_) {
      TL_LOGI("Station IP assigned: " IPSTR, IP2STR(&event->ip));
    }
    return;
  }

  // 2. 在同一个事件循环内统计关联数，不用它决定是否允许校时
  switch (id) {
    case WIFI_EVENT_AP_START:
      service.clients_ = 0;
      TL_LOGI("AP start event received");
      break;
    case WIFI_EVENT_AP_STACONNECTED: {
      const auto *event = static_cast<const wifi_event_ap_staconnected_t *>(data);
      ++service.clients_;
      TL_LOGI("Station connected, aid=%u clients=%u", unsigned(event->aid), service.clients_);
      break;
    }
    case WIFI_EVENT_AP_STADISCONNECTED: {
      const auto *event = static_cast<const wifi_event_ap_stadisconnected_t *>(data);
      if (service.clients_) {
        --service.clients_;
      }
      TL_LOGW("Station disconnected, aid=%u clients=%u reason=%u (%s)",
              unsigned(event->aid), service.clients_, unsigned(event->reason), reasonName(event->reason));
      break;
    }
    case WIFI_EVENT_AP_STOP:
      service.clients_ = 0;
      TL_LOGI("AP stop event received");
      service.stop_seen_.store(true);
      break;
    default: break;
  }
}

esp_err_t WifiService::prepareNetwork() {
  // 1. TCP/IP 栈和默认事件循环全局复用，不随热点销毁
  if (network_ready_) {
    TL_LOGD("Reusing netif stack and event loop");
    return ESP_OK;
  }
  ESP_RETURN_ON_ERROR(esp_netif_init(), tTag, "Initialize netif");

  // 2. 已经存在默认事件循环时直接借用
  const auto result = esp_event_loop_create_default();
  if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {
    return result;
  }
  TL_LOGD("TCP/IP ready, default loop %s", result == ESP_OK ? "created" : "reused");
  network_ready_ = true;
  return ESP_OK;
}

esp_err_t WifiService::startAp() {
  // 1. 准备共享资源
  if (initialized_) {
    return ESP_ERR_INVALID_STATE;
  }
  TL_LOGI("Starting SoftAP, SSID=%s", tApSsid);
  ESP_RETURN_ON_ERROR(prepareNetwork(), tTag, "Prepare network");

  // 2. 只使用 RAM 保存本次 Wi-Fi 配置
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  init.nvs_enable = 0;
  ESP_RETURN_ON_ERROR(esp_wifi_init(&init), tTag, "Initialize Wi-Fi");
  initialized_ = true;
  ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), tTag, "Set RAM storage");
  ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_AP), tTag, "Set AP mode");

  // 3. 创建 AP 网络接口并等待默认事件处理器启动 DHCP
  ESP_RETURN_ON_ERROR(configureAp(), tTag, "Configure AP");
  stop_seen_.store(false);
  ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onNetworkEvent,
                                                         this, &wifi_handler_), tTag, "Watch AP");
  ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_ASSIGNED_IP_TO_CLIENT,
                                                         onNetworkEvent, this, &ip_handler_), tTag, "Watch DHCP");
  TL_LOGD("Wi-Fi initialized, AP and IP handlers registered");
  ESP_RETURN_ON_ERROR(esp_wifi_start(), tTag, "Start AP");
  started_ = true;
  return waitForAddress();
}

esp_err_t WifiService::configureAp() {
  // 1. 显式创建默认 AP 接口，以便分步处理失败
  const esp_netif_config_t config = ESP_NETIF_DEFAULT_WIFI_AP();
  ap_ = esp_netif_new(&config);
  if (!ap_) {
    return ESP_ERR_NO_MEM;
  }
  ESP_RETURN_ON_ERROR(esp_netif_attach_wifi_ap(ap_), tTag, "Attach AP");
  ESP_RETURN_ON_ERROR(esp_wifi_set_default_wifi_ap_handlers(), tTag, "Register AP events");

  // 2. 通过 DHCP 告知手机使用设备作为 DNS
  esp_netif_dns_info_t dns{};
  dns.ip.type = ESP_IPADDR_TYPE_V4;
  dns.ip.u_addr.ip4.addr = inet_addr(tApAddress);
  uint8_t offer_dns = 1;
  ESP_RETURN_ON_ERROR(esp_netif_set_dns_info(ap_, ESP_NETIF_DNS_MAIN, &dns), tTag, "Set DNS");
  ESP_RETURN_ON_ERROR(esp_netif_dhcps_option(ap_, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER,
                                            &offer_dns, sizeof(offer_dns)), tTag, "Offer DNS");

  TL_LOGD("DHCP DNS offer configured: %s", tApAddress);

  // 3. SSID 长度不包含结尾的空字符
  wifi_config_t wifi{};
  constexpr size_t tSsidLength = sizeof(tApSsid) - 1;
  static_assert(tSsidLength > 0 && tSsidLength <= sizeof(wifi.ap.ssid));
  std::memcpy(wifi.ap.ssid, tApSsid, tSsidLength);
  wifi.ap.ssid_len = tSsidLength;
  wifi.ap.authmode = WIFI_AUTH_OPEN;
  wifi.ap.channel = 1;
  wifi.ap.max_connection = 2;
  TL_LOGI("Auth=OPEN channel=%u max_clients=%u", unsigned(wifi.ap.channel),
          unsigned(wifi.ap.max_connection));
  return esp_wifi_set_config(WIFI_IF_AP, &wifi);
}

esp_err_t WifiService::waitForAddress() {
  // 1. 最多等约 2 秒，确认实际 IP 和 DHCP 状态
  esp_netif_ip_info_t ip{};
  esp_netif_dhcp_status_t status{};
  for (int attempt = 0; attempt < 40; ++attempt) {
    if (esp_netif_is_netif_up(ap_) && esp_netif_get_ip_info(ap_, &ip) == ESP_OK &&
        esp_netif_dhcps_get_status(ap_, &status) == ESP_OK &&
        ip.ip.addr == inet_addr(tApAddress) && status == ESP_NETIF_DHCP_STARTED) {
      // 从 DHCP 服务端读回实际发布选项，避免仅凭 set 成功判断。
      uint8_t offered = 0;
      esp_netif_dns_info_t dns{};
      ESP_RETURN_ON_ERROR(esp_netif_dhcps_option(ap_, ESP_NETIF_OP_GET, ESP_NETIF_DOMAIN_NAME_SERVER,
                                                &offered, sizeof(offered)), tTag, "Read DHCP offer");
      ESP_RETURN_ON_ERROR(esp_netif_get_dns_info(ap_, ESP_NETIF_DNS_MAIN, &dns), tTag, "Read DNS");
      if (!offered || dns.ip.u_addr.ip4.addr != ip.ip.addr) {
        TL_LOGE("DHCP DNS mismatch, offer=%u DNS=" IPSTR, unsigned(offered), IP2STR(&dns.ip.u_addr.ip4));
        return ESP_ERR_INVALID_STATE;
      }
      TL_LOGI("AP ready, IP=" IPSTR " DHCP started, DNS=" IPSTR,
              IP2STR(&ip.ip), IP2STR(&dns.ip.u_addr.ip4));
      return ESP_OK;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }

  // 2. 地址不一致时禁止发布二维码
  TL_LOGE("AP not ready, IP=" IPSTR " DHCP started=%s", IP2STR(&ip.ip),
          status == ESP_NETIF_DHCP_STARTED ? "true" : "false");
  return ESP_ERR_TIMEOUT;
}

esp_err_t WifiService::unregisterEvents() {
  // 逐个撤销本轮成功注册的监听器，注销失败保留句柄供重试。
  if (ip_handler_) {
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_unregister(
        IP_EVENT, IP_EVENT_ASSIGNED_IP_TO_CLIENT, ip_handler_), tTag, "Remove IP handler");
    ip_handler_ = nullptr;
  }
  if (wifi_handler_) {
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_unregister(
        WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler_), tTag, "Remove AP handler");
    wifi_handler_ = nullptr;
  }
  return ESP_OK;
}

esp_err_t WifiService::stopAp() {
  // 1. 停止无线电，失败时保留句柄供再次清理
  if (started_) {
    ESP_RETURN_ON_ERROR(esp_wifi_stop(), tTag, "Stop AP");
    started_ = false;
    // 停止事件异步送达，只在校时任务内短暂等待。
    for (int i = 0; i < 50 && !stop_seen_.load(); ++i) {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (!stop_seen_.load()) {
      TL_LOGW("AP stop event not observed within 500 ms");
    }
  }

  // 2. 解除默认处理器并销毁本轮接口
  ESP_RETURN_ON_ERROR(unregisterEvents(), tTag, "Remove event handlers");
  if (ap_) {
    esp_netif_destroy_default_wifi(ap_);
    ap_ = nullptr;
  }

  // 3. 释放驱动和缓冲区
  if (initialized_) {
    ESP_RETURN_ON_ERROR(esp_wifi_deinit(), tTag, "Deinitialize Wi-Fi");
    initialized_ = false;
    TL_LOGI("Wi-Fi stopped, handlers and driver released");
  }
  return ESP_OK;
}

}
