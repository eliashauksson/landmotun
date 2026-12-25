// The buttons at the right edge that turn the view: a compass (north up), 2D or 3D, and the
// whole map. The keys for them (view_input.hpp) call the same functions (view_camera.hpp).
#pragma once

#include "core/view2d.hpp"
#include "render/map_view.hpp"

struct ControlsState;
struct ViewDrags;
struct ViewState;

// Draws them in a column below the top buttons and carries them out. Recorded as "view", with
// "view/north", "view/2D", "view/3D" and "view/whole map".
void view_group(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                lm::ViewportPx viewport, ViewDrags& drags);
