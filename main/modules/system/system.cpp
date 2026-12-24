#include "modules/system/system.hpp"

#include "modules/system_monitor/system_monitor.hpp"
#include "modules/time/time_service.hpp"

namespace t_lucky {

void system_init() {
  // 1. 恢复时间，失败时主页保持未校准
  TimeService::instance().init();

  // 2. 独立启动系统监控
  // SystemMonitor::start();
}
    
}
