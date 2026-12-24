// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "button_input.hpp"
namespace t_lucky {
bool ButtonInput::init() {
  // 1. 将 BOOT 和用户键配置为上拉输入，关闭中断
  gpio_config_t config{};
  config.pin_bit_mask = (1ULL << GPIO_NUM_0) | (1ULL << GPIO_NUM_18);
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = GPIO_PULLUP_ENABLE;
  config.pull_down_en = GPIO_PULLDOWN_DISABLE;
  config.intr_type = GPIO_INTR_DISABLE;

  // 2. 应用 GPIO 配置并记录是否就绪
  ready_ = gpio_config(&config) == ESP_OK;
  return ready_;
}
ButtonPress ButtonInput::sample(ButtonId id, uint64_t now_ms) {
  // 1. 未初始化时不产生按键事件
  if (!ready_) return ButtonPress::NONE;

  // 2. 按低电平有效读取指定按键，更新各自的消抖状态
  if (id == ButtonId::Boot) return boot_.update(gpio_get_level(GPIO_NUM_0) == 0, now_ms);
  if (id == ButtonId::Key) return key_.update(gpio_get_level(GPIO_NUM_18) == 0, now_ms);
  return ButtonPress::NONE;  // PWR 归 PMU 管理
}
}
