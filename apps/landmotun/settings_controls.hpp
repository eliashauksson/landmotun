// The panel's settings rows: one section for each table of the config, each row
// with its help (help.hpp). Split out of controls.cpp.
#pragma once

#include "core/config.hpp"

// Widths in font sizes, so they follow the display scale. They are fixed
// because the panel sizes itself to its contents.
inline constexpr float input_width = 11.0f;

// run_locked: the settings a run reads when it starts cannot be edited.
void settings_section(lm::Config& settings, bool run_locked);
