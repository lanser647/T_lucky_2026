#include "modules/system/system.hpp"

#include "modules/system_monitor/system_monitor.hpp"

namespace t_lucky {

void system_init() {
  SystemMonitor::start();

  // TODO: 接入硬件监控、空闲管理、计时提醒和按需扫码校时。
  // 后台任务需等 UI 就绪后再向页面发送更新。
}

}
