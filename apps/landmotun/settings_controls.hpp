// The old panel's settings rows, each with its help (help.hpp): the tables of the config that
// make a new map. The bar has [time]'s step, and the panel
// "Processes" (process_panel.hpp) the tables that a run reads.
#pragma once

#include "core/config.hpp"

// Widths in font sizes, so they follow the display scale. They are fixed
// because the panel sizes itself to its contents.
inline constexpr float input_width = 11.0f;

void settings_section(lm::Config& settings);
