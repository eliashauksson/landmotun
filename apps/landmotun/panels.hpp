// The panels at the right of the window, of which one is open at a time: "Processes"
// (process_panel.hpp) and "Help" (help.hpp), opened by the buttons at the top right,
// "Uplift and rain" (forcing_panel.hpp), opened by the bar's button, and "3D look"
// (look_panel.hpp), opened by the button in the lower right corner. This file has what they
// share: opening and closing, their place, and those buttons.
#pragma once

#include <optional>
#include <span>

#include <imgui.h>

#include "places.hpp"

struct ControlsState;
struct ViewState;

enum class Panel { none, processes, help, forcing, look };

// Opens it in place of any other, or closes it if it is the open one.
void toggle_panel(ControlsState& state, Panel panel);

// "Processes", which says how many values differ from the defaults, the world on screen, which
// opens the page of worlds (worlds_page.hpp), and "Help". Recorded as "top".
void top_buttons(ControlsState& state);

// Draws the panel that is open: its window at its place, with its title and an x, recorded
// under panel_name, and its content. Its right edge is place_gap() left of the view group. Its
// lower limit is place_gap() above the corner button if one was drawn, else above the bar.
// While a page is open (page.hpp) its header and foot are the limits.
// Processes and Help hang below the top buttons, the other two stand on the lower limit. Never
// higher than the room between; they scroll. Help is as high as the room, at most 40 font
// sizes; the others are as high as their content. The 3D look closes in 2D, whoever switched
// the view.
void open_panel(ControlsState& state, ViewState& views);

const char* panel_name(Panel panel);  // not of Panel::none

// Opens the help, or closes it, if F1 was pressed; while the controls are hidden it shows them,
// and the help with them. After the panels are drawn.
void show_wanted_help(ControlsState& state);

// Where the open panel was drawn in the last frame; nothing if there was none.
std::optional<Box> open_panel_box(const ControlsState& state);
// What stands over the land ends here at the right: place_gap() left of the open panel, or of the
// view group if none is open.
float free_right(const ControlsState& state);

// A button that opens and closes a panel, lit while that is open, with text of several colours,
// text_size times the font's. In the middle of its line, also if it is taller than the others.
// Recorded as place. It explains itself unless its panel is open, which that would cover.
void panel_button(ControlsState& state, Panel panel, const char* place,
                  std::span<const ColouredLine> lines, float text_size = 1.0f);
