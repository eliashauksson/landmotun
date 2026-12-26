// The help on settings: an entry at the mouse, for a control (explain), and the panel "Help",
// which lists the keys and then every entry by topic, and can be searched. The texts are in
// io/settings_help.hpp.
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "io/settings_help.hpp"
#include "places.hpp"
#include "session/number_settings.hpp"

struct ControlsState;

inline constexpr float tooltip_width = 24.0f;  // font sizes, of a text at the mouse

struct HelpState {
    std::string searched;  // in the panel's search box
    // Which topics are open while nothing is searched: the keys, then those of lm::HelpTopic.
    std::array<bool, 6> open{true};
    std::vector<const lm::SettingHelp*> shown;  // the entries drawn in the last frame
};

// What a setting or control is called on screen.
std::string name_on_screen(std::string_view section, std::string_view key);

// Shows the entry at the mouse when it rests on the last item, also a disabled one:
// its name, unit, allowed values, config key, text and shortcut. A missing entry says so in red.
void explain(std::string_view section, std::string_view key);
// The same for a number, with the unit and the range that it has on screen.
void explain(const lm::NumberSetting& setting);
// mark (places.hpp) and explain, for a control of its own.
void mark_explained(Places& places, const char* place, std::string_view section,
                    std::string_view key);

// The content of the panel "Help" (panels.hpp): a search, the keys and the topics, each with a
// line that opens and closes it, recorded as "help/<topic>". While something is searched, the
// topics with a match are open and the others not shown. F1 toggles it (view_input.hpp).
void help_panel(ControlsState& state);
