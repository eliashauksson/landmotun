// The help on settings: the (?) beside each one, whose tooltip is its entry, and
// the Help window, which lists every entry and can be searched. The text is in
// io/settings_help.hpp.
#pragma once

#include <imgui.h>

struct HelpState {
    bool open = false;
    ImGuiTextFilter filter;  // the window's search box
};

// Draws a (?) after the last item. Hovering it shows the entry for section and
// key, also while the setting is disabled. A missing entry says so in red.
void help_marker(const char* section, const char* key);

// Draws the window while it is open. F1 toggles it (view_input.hpp).
void help_window(HelpState& help);
