// The bar at the bottom of the window: one step, play and pause, the clock, the sea's
// level if that moves, the pace, the step size, and uplift and rain (forcing_panel.hpp). The
// keys for them (view_input.hpp) call the same functions.
#pragma once

#include <optional>
#include <string>

#include <imgui.h>

struct ControlsState;

// What the list of step sizes remembers while it is open.
struct OtherStepSize {
    bool shown = false;  // "Other..." was chosen: a field to type in
    bool focus = false;  // give the field the keyboard
    std::string typed;
    std::string problem;  // why what was typed is refused
};

// The bar's window at its place, which the flight's line takes in flight (flight_view.hpp); then
// end_place. more: as in begin_place.
void begin_bar(ImGuiWindowFlags more = 0);

// Draws the bar and carries out its buttons.
void bar(ControlsState& state);

// Plays, or pauses what plays; nothing while a map is made or the run is held.
void toggle_run(ControlsState& state);

// For a run under way from its next step.
void set_pace(ControlsState& state, double pace_yr_per_s);

// Paused: any finite number above 0; Play checks the whole config. Playing: the config the
// run was started with, with this step size, must pass check_config; it counts from the
// next step. Returns what is wrong with it, and then changes nothing.
std::optional<std::string> set_step_size(ControlsState& state, double years);
