// The pin that a click puts on the ground (view_input.hpp) and the card beside it, which says
// what the simulation holds there (session/cell_card.hpp). Both follow a run and the view. The
// card reads the cells, never the made-up ground between them.
#pragma once

#include "core/view2d.hpp"
#include "render/map_view.hpp"
#include "view_camera.hpp"

struct ControlsState;
struct FrameSize;

struct Pin {
    lm::WorldPoint spot;
    lm::CellIndex cell;  // of the map, that spot is in
};

// Draws them, if state.pin is set and the controls are not hidden. The pin is a red dot in a
// white ring on the drawn ground, or the ring alone where a hill hides the spot, and is
// recorded as "pin", and the dot as "pin/dot", if it is in the window. The card, "card", stands
// right of it, or left where there is no room, inside what the groups, the open panel, the old
// panel and the numbers leave free. Where that is too narrow it gives way and only the pin is
// drawn. Its x drops the pin.
// Call it once the frame's camera is final.
void probe_card(ControlsState& state, const ViewState& views, const lm::MapRenderer& renderer,
                const FrameSize& frame);

float least_card_width();
// Where the free part of the window ends at the right, left of the view group and the open
// panel.
float free_right(const ControlsState& state);
