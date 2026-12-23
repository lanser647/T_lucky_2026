// DNS response adapted from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified for T_lucky: bounded queries and session-owned AP address.
#include "modules/time_sync/captive_dns.hpp"

#include <cerrno>
#include <cstring>
#include <unistd.h>

#include "esp_timer.h"
#include "lwip/sockets.h"
#include "modules/log/log.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:DNS";

size_t prepareAnswer(uint8_t *packet, size_t length, uint32_t address, unsigned &type) {
  // 1. 仅接受标准查询中的一个未压缩问题
  if (length < 17 || (packet[2] & 0xF8) || packet[4] != 0 || packet[5] != 1) {
    return 0;
  }
  size_t pos = 12;
  while (pos < length && packet[pos]) {
    const auto size = packet[pos];
    if (size > 63) {
      return 0;
    }
    pos += size + 1;
  }
  if (pos - 12 >= 255 || pos + 5 > length) {
    return 0;
  }

  // 2. 保留 ID 和问题，丢弃请求的附加记录
  type = (packet[pos + 1] << 8) | packet[pos + 2];
  const bool is_ipv4 = type == 1 && packet[pos + 3] == 0 && packet[pos + 4] == 1;
  pos += 5;
  packet[2] = 0x84 | (packet[2] & 1);
  packet[3] = 0;
  std::memset(packet + 6, 0, 6);

  // 3. 所有 IN/A 指向设备，TTL 为零。其他类型返回空答案
  if (is_ipv4) {
    constexpr uint8_t tRecord[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4};
    packet[7] = 1;
    std::memcpy(packet + pos, tRecord, sizeof(tRecord));
    pos += sizeof(tRecord);
    std::memcpy(packet + pos, &address, sizeof(address));
    pos += sizeof(address);
  }
  return pos;
}

}

esp_err_t CaptiveDns::start(const char *address) {
  // 1. 创建 UDP socket
  window_us_ = esp_timer_get_time();
  queries_ = warnings_ = 0;
  socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (socket_ < 0) {
    TL_LOGE("UDP socket failed, errno=%d", errno);
    return ESP_FAIL;
  }

  // 2. 仅监听热点地址的 53 端口
  address_ = inet_addr(address);
  sockaddr_in local{};
  local.sin_family = AF_INET;
  local.sin_port = htons(53);
  local.sin_addr.s_addr = address_;
  if (bind(socket_, reinterpret_cast<sockaddr *>(&local), sizeof(local)) != 0) {
    TL_LOGE("Bind %s:53 failed, errno=%d", address, errno);
    stop();
    return ESP_FAIL;
  }
  TL_LOGI("DNS ready, UDP %s:53", address);
  return ESP_OK;
}

bool CaptiveDns::allowLog(bool warning) {
  // 仅限制输出，不限制 DNS 应答。异常和正常请求分别计数。
  const auto now = esp_timer_get_time();
  if (now - window_us_ >= 1000000) {
    window_us_ = now;
    queries_ = warnings_ = 0;
  }
  return warning ? warnings_++ < 2 : queries_++ < 5;
}

bool CaptiveDns::poll() {
  // 1. 最多阻塞 100 ms，便于及时处理取消和超时
  fd_set reads;
  FD_ZERO(&reads);
  FD_SET(socket_, &reads);
  timeval timeout{0, 100000};
  const int ready = select(socket_ + 1, &reads, nullptr, nullptr, &timeout);
  if (ready == 0 || (ready < 0 && errno == EINTR)) {
    return true;
  }
  if (ready < 0) {
    TL_LOGE("DNS select failed, errno=%d", errno);
    return false;
  }

  // 2. 为应答预留 16 字节，异常或畸形查询不影响下一次请求
  uint8_t packet[512];
  sockaddr_in client{};
  socklen_t size = sizeof(client);
  auto *peer = reinterpret_cast<sockaddr *>(&client);
  const int count = recvfrom(socket_, packet, sizeof(packet) - 16, MSG_DONTWAIT, peer, &size);
  if (count < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
      return true;
    }
    TL_LOGE("DNS receive failed, errno=%d", errno);
    return false;
  }
  unsigned type = 0;
  const auto length = prepareAnswer(packet, count, address_, type);
  if (!length) {
    if (allowLog(true)) {
      TL_LOGW("Invalid DNS query, bytes=%d", count);
    }
    return true;
  }

  // 3. 用事务号关联收发，不记录手机访问的域名
  const unsigned id = (packet[0] << 8) | packet[1];
  const auto sent = sendto(socket_, packet, length, MSG_DONTWAIT, peer, size);
  if (sent != static_cast<ssize_t>(length)) {
    const int error = sent < 0 ? errno : 0;
    if (allowLog(true)) {
      TL_LOGW("DNS reply failed, id=%04x type=%u errno=%d", id, type, error);
    }
  } else if (allowLog(false)) {
    TL_LOGD("DNS query id=%04x type=%u reply=%s bytes=%zu", id, type, packet[7] ? "A" : "empty", length);
  }
  return true;
}

esp_err_t CaptiveDns::stop() {
  if (socket_ < 0) {
    return ESP_OK;
  }
  if (close(socket_) != 0) {
    const int error = errno;
    TL_LOGW("DNS close failed, errno=%d", error);
    if (error == EBADF) {
      socket_ = -1;
    }
    return ESP_FAIL;
  }
  socket_ = -1;
  TL_LOGI("DNS stopped");
  return ESP_OK;
}

}
