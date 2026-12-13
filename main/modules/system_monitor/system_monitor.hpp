#pragma once

namespace t_lucky {

// 调试用常驻任务，独立于 UI，创建失败不影响启动。
class SystemMonitor {
public:
  static void start();
};

}
