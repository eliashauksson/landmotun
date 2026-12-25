// The panel's settings rows, each with its help (help.hpp): one section for each table of
// the config but [time], whose step the bar has, and the 3D view's scales. Split out of controls.cpp.
#pragma once

#include "core/config.hpp"
#include "core/view3d.hpp"

// Widths in font sizes, so they follow the display scale. They are fixed
// because the panel sizes itself to its contents.
inline constexpr float input_width = 11.0f;

// run_locked: the settings a run reads when it starts cannot be edited.
void settings_section(lm::Config& settings, bool run_locked);

// How much taller the 3D view draws the heights, and how wide the rivers.
void scale_rows(double& exaggeration, lm::Look& look);
