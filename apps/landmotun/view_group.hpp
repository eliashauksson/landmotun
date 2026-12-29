// The buttons at the right edge that turn the view: a compass (north up), 2D or 3D, a flight,
// and the whole map. The keys for them (view_input.hpp) call the same functions (view_camera.hpp).
#pragma once

#include <imgui.h>

#include "core/view2d.hpp"
#include "render/map_view.hpp"

struct ControlsState;
struct ViewState;

// The needle of a compass of this radius, for a view that looks along azimuth_deg.
void compass_needle(ImDrawList* draw, ImVec2 centre, float radius, double azimuth_deg);

// Draws them in a column below the top buttons and carries them out. Recorded as "view", with
// "view/north", "view/2D", "view/3D", "view/fly" and "view/whole map", and before a flight
// "view/small plane" and "view/jet".
void view_group(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                lm::ViewportPx viewport);
