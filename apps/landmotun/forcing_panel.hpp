// Uplift and rain of the world on screen: the bar's button that shows them, and the panel
// "Uplift and rain" behind it. A change is queued for the next step, also while playing.
#pragma once

#include "number_field.hpp"
#include "sim/commands.hpp"

struct ControlsState;

struct ForcingPanelState {
    NumberField uplift;
    NumberField rain;
};

// The button, with a line for each. Yellow: a value that waits for the next step.
void forcing_button(ControlsState& state);
float forcing_button_height();

// Draws the panel as the open one.
void forcing_panel(ControlsState& state);

// Queues the value, in the world's units, if it differs from the one waiting or, if none is,
// from the world's. It must be finite and at least 0.
void change_forcing(ControlsState& state, lm::CommandKind kind, double value);
