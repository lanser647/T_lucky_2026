#pragma once
#include "platform/button/db_button_logic.hpp"

namespace t_lucky {

struct ButtonEvent {
  ButtonId id;
  ButtonPress press;
  uint32_t generation;
};

enum class ButtonTarget { Blocked, Reminder, Flashlight, Menu, Wake, Page };

inline ButtonTarget buttonTarget(bool stopping, bool reminder, bool flashlight, bool menu, bool off) {
  if (stopping) return ButtonTarget::Blocked;
  if (reminder) return ButtonTarget::Reminder;
  if (flashlight) return ButtonTarget::Flashlight;
  if (menu) return ButtonTarget::Menu;
  return off ? ButtonTarget::Wake : ButtonTarget::Page;
}

}
