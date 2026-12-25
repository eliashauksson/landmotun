// The group at the top left: a button that says what colours the ground and opens the list to
// choose it, the rivers and the water from, and the legend of the colours.
#pragma once

struct ControlsState;
struct ViewState;

namespace lm {
class MapRenderer;
}

// Draws both ("colours" and "legend") and carries out what is chosen. The legend stands beside
// the button, in a narrow window below it.
void colour_group(ControlsState& state, lm::MapRenderer& renderer, const ViewState& views);
