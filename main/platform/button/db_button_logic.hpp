// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#pragma once

#include <cstdint>

namespace t_lucky {

enum class ButtonId : uint8_t { Boot, Power, Key };
enum class ButtonPress : uint8_t {
    NONE,
    SHORT,
    LONG,
};

// 每个实例跟踪一个按键，区分原始电平变化和消抖后的稳定状态。
class ButtonLogic {
public:
    void waitRelease() { _waiting = true; }
    ButtonPress update(bool pressed, uint64_t now_ms);

private:
    bool _waiting = false;
    bool _raw_pressed = false;
    bool _stable_pressed = false;
    bool _long_reported = false;
    uint64_t _raw_changed_ms = 0;
    uint64_t _pressed_at_ms = 0;
};

}
