// What the 3D view does not draw to scale: said at the lower right by a button, which opens
// the panel "3D look" (panels.hpp) to change it.
#pragma once

struct ControlsState;
struct ViewState;

// In 3D only, at the lower right above the bar, with lm::scale_text of the last frame drawn;
// kept in ControlsState::corner_text. While the controls are hidden, and in flight, its text
// stands there alone. Recorded as "notice", the button in it as "notice/look".
void corner_button(ControlsState& state, const ViewState& views);

// The content of the panel: how tall heights are drawn, how wide rivers, and whether there is
// ground between the cells.
void look_panel(ControlsState& state, ViewState& views);
