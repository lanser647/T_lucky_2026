#pragma once
#include "modules/button/button_event.hpp"

namespace t_lucky {

bool button_init();
bool takeButton(ButtonEvent &event);
void discardButtons();

}
