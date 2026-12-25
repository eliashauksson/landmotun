// The help on settings: an entry at the mouse, for a control itself (explain) or for the
// (?) beside it (help_marker), and
// the panel "Help", which lists every entry and can be searched. The text is in
// io/settings_help.hpp.
#pragma once

#include <imgui.h>

struct ControlsState;

struct HelpState {
    ImGuiTextFilter filter;  // the panel's search box
};

// Draws a (?) after the last item. Hovering it shows the entry for section and
// key, also while the setting is disabled. A missing entry says so in red.
void help_marker(const char* section, const char* key);

// Shows the entry at the mouse when it rests on the last item, also a disabled one. shortcut,
// if there is one, is the key that does the same, as the last line. A process value has the
// unit and the range that the panel "Processes" shows. A missing entry says so in red.
void explain(const char* section, const char* key, const char* shortcut = nullptr);

// Draws the help as the open panel (panels.hpp). F1 toggles it (view_input.hpp).
void help_panel(ControlsState& state);
