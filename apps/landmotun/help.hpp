// The help on settings: an entry at the mouse, for a control (explain), and the panel "Help",
// which lists every entry and can be searched. The text is in io/settings_help.hpp.
#pragma once

#include <string>
#include <string_view>

#include <imgui.h>

#include "session/number_settings.hpp"

struct ControlsState;

inline constexpr float tooltip_width = 24.0f;  // font sizes, of a text at the mouse

struct HelpState {
    ImGuiTextFilter filter;  // the panel's search box
};

// What a setting or control is called on screen.
std::string name_on_screen(std::string_view section, std::string_view key);

// Shows the entry at the mouse when it rests on the last item, also a disabled one. shortcut,
// if there is one, is the key that does the same, as the last line. A missing entry says so in red.
void explain(std::string_view section, std::string_view key, const char* shortcut = nullptr);
// The same for a number, with the unit and the range that it has on screen.
void explain(const lm::NumberSetting& setting);

// The content of the panel "Help" (panels.hpp). F1 toggles it (view_input.hpp).
void help_panel(ControlsState& state);
