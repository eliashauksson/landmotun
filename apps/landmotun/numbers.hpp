// The technical numbers at the left below the legend, which F3 shows and hides: speed, what the
// view draws, how long steps and pictures take, the map, and the last messages.
#pragma once

#include "core/view2d.hpp"
#include "render/map_view.hpp"
#include "view_camera.hpp"

struct ControlsState;

// Draws them, recorded as "numbers", if state.show_numbers is set. They give way where they
// would reach the open panel, or would leave no room for the pinned card that is there without
// them.
void numbers(ControlsState& state, const ViewState& views, const lm::MapRenderer& renderer,
             lm::ViewportPx viewport);
