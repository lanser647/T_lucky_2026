#pragma once

namespace t_lucky {

// 在显示器顶层显示非阻塞轻提示，新提示立即替换旧提示。
class Toast {
public:
  static void show(const char *text);
};

}
