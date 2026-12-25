// The old panel's settings rows, each with its help (help.hpp): the tables of the config that
// make a new map, and the 3D view's scales. The bar has [time]'s step, and the panel
// "Processes" (process_panel.hpp) the tables that a run reads.
#pragma once

#include "core/config.hpp"
#include "core/view3d.hpp"

// Widths in font sizes, so they follow the display scale. They are fixed
// because the panel sizes itself to its contents.
inline constexpr float input_width = 11.0f;

void settings_section(lm::Config& settings);

// How much taller the 3D view draws the heights, and how wide the rivers.
void scale_rows(double& exaggeration, lm::Look& look);
