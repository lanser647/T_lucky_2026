// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "db_button_logic.hpp"

namespace t_lucky {

namespace {
constexpr uint64_t kDebounceMs = 25;
constexpr uint64_t kLongPressMs = 1500;
}

ButtonPress ButtonLogic::update(bool pressed, uint64_t now_ms)
{
    // 1. 记录原始电平变化的时间
    if (pressed != _raw_pressed) {
        _raw_pressed = pressed;
        _raw_changed_ms = now_ms;
    }

    // 启动或切换覆盖层后，等旧按压稳定释放才接受下一次。
    if (_waiting) {
        if (!pressed && now_ms - _raw_changed_ms >= kDebounceMs) {
            *this = {};
        }
        return ButtonPress::NONE;
    }

    // 2. 消抖后确认按下，从原始变化时刻开始计时
    const bool stable_transition = _raw_pressed != _stable_pressed && now_ms - _raw_changed_ms >= kDebounceMs;
    if (stable_transition && _raw_pressed) {
        _stable_pressed = true;
        _pressed_at_ms = _raw_changed_ms;
        _long_reported = false;
    }
    if (!_stable_pressed) {
        return ButtonPress::NONE;
    }

    // 3. 计算按住时长，每次按下最多上报一次长按
    const uint64_t held_until_ms = _raw_pressed ? now_ms : _raw_changed_ms;
    ButtonPress event = ButtonPress::NONE;
    if (!_long_reported && held_until_ms - _pressed_at_ms >= kLongPressMs) {
        _long_reported = true;
        event = ButtonPress::LONG;
    }

    // 4. 确认松开后复位按下状态，未报过长按才返回短按
    if (stable_transition && !_raw_pressed) {
        _stable_pressed = false;
        if (!_long_reported) {
            return ButtonPress::SHORT;
        }
    }
    return event;
}

}
