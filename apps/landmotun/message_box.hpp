// The message above the bar: the outcome of the last action, or what went wrong. Its words
// and how long it shows are in session/messages.hpp.
#pragma once

struct ControlsState;

// Whether there is a message to show now. While the controls are hidden only a problem is.
bool message_shown(const ControlsState& state);

// Draws it, if it is shown, in the middle of what an open panel leaves free.
void message_box(ControlsState& state);

// What its x and Esc do.
void close_message(ControlsState& state);
