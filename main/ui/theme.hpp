#pragma once

#include <cstdint>

#include "modules/storage/storage_nvs.hpp"

namespace t_lucky {

enum class UiTheme : uint8_t { Pink = 0, Huang = 1 };

struct ThemePalette {
  uint32_t bg;
  uint32_t card;
  uint32_t card_border;
  uint32_t button;
  uint32_t button_pressed;
  uint32_t primary;
  uint32_t danger;
  uint32_t accent;
  uint32_t accent_soft;
  uint32_t text;
  uint32_t text_muted;
  uint32_t track;
  uint32_t progress;
  uint32_t switch_on;
  uint32_t roller_dim;
  uint32_t wood;
  uint32_t board_bg;
  uint32_t tile_empty;
  uint32_t tile_2;
  uint32_t tile_4;
  uint32_t tile_text_light;
  uint32_t pill_bg;
  uint32_t nav_indicator;
};

constexpr ThemePalette tPinkTheme = {
  .bg = 0xF8EFED,
  .card = 0xFFFBFA,
  .card_border = 0xECD8D8,
  .button = 0xECD8D8,
  .button_pressed = 0xDFC0C5,
  .primary = 0xDCA8B5,
  .danger = 0xE7B4BE,
  .accent = 0x98636F,
  .accent_soft = 0x98636F,
  .text = 0x48363C,
  .text_muted = 0x997D83,
  .track = 0xDCCED0,
  .progress = 0xC58E9B,
  .switch_on = 0xBD7187,
  .roller_dim = 0xA48087,
  .wood = 0xA75428,
  .board_bg = 0xDFC5C7,
  .tile_empty = 0xEEDCDD,
  .tile_2 = 0xFFF9F6,
  .tile_4 = 0xFBE5E2,
  .tile_text_light = 0x36262C,
  .pill_bg = 0x5A3D45,
  .nav_indicator = 0x98636F,
};

constexpr ThemePalette tHuangTheme = {
  .bg = 0x160E11,
  .card = 0x2A191F,
  .card_border = 0x522D39,
  .button = 0x3B212A,
  .button_pressed = 0x522D39,
  .primary = 0xA94553,
  .danger = 0x8F3340,
  .accent = 0xC85A67,
  .accent_soft = 0xD4A3A8,
  .text = 0xF6EAE4,
  .text_muted = 0x9B7780,
  .track = 0x432832,
  .progress = 0xC85A67,
  .switch_on = 0xC85A67,
  .roller_dim = 0x9B7780,
  .wood = 0xE39B6D,
  .board_bg = 0x321C24,
  .tile_empty = 0x472833,
  .tile_2 = 0x5C3442,
  .tile_4 = 0x733E4E,
  .tile_text_light = 0xF6EAE4,
  .pill_bg = 0x4A232E,
  .nav_indicator = 0xF6EAE4,
};

inline UiTheme currentThemeId() {
  return StorageNvs::instance().settings().ui_theme == 0 ? UiTheme::Pink : UiTheme::Huang;
}

inline bool isHuangTheme() {
  return currentThemeId() == UiTheme::Huang;
}

inline const ThemePalette &currentTheme() {
  return isHuangTheme() ? tHuangTheme : tPinkTheme;
}

}
