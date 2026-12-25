// The panel "Processes": the 20 values of the five processes (session/process_settings.hpp),
// for the world on screen. A change counts from the next step, also while playing.
#pragma once

#include <cstddef>
#include <set>
#include <string_view>
#include <vector>

#include "core/config.hpp"
#include "number_field.hpp"

struct ControlsState;

struct ProcessPanelState {
    std::vector<NumberField> fields;           // in the order of lm::process_settings
    std::set<std::string_view> all_of_group;  // the groups that show all their values
};

// Draws it as the open panel.
void process_panel(ControlsState& state);

// How many of the 20 differ from the defaults.
std::size_t changed_processes(const ControlsState& state);

// Takes the 20 values of next, which lm::refusal must not refuse, into the panel's settings.
// While playing the run goes on with them from its next step, and with nothing else of the
// settings.
void change_processes(ControlsState& state, const lm::Config& next);
