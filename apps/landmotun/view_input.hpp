// The app's keys, and the mouse on the 2D map and the 3D view.
#pragma once

#include <optional>

#include "controls.hpp"
#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "render/map_view.hpp"

// The window as of this frame.
struct FrameSize {
    lm::ViewportPx viewport;  // in framebuffer pixels
    // Framebuffer pixels per window unit, which differ on a scaled display.
    double pixels_per_unit_x = 1.0;
    double pixels_per_unit_y = 1.0;
};

// Which 3D drags are going on.
struct OrbitDrags {
    bool orbit = false;  // left button
    bool pan = false;    // right button
};

// The drags going on, in either view.
struct ViewDrags {
    bool flat = false;
    OrbitDrags orbit;
};

// The keys that act in both views: V (2D/3D, given a depth buffer), F12
// (screenshot) and F1 (settings help). Home belongs to handle_view_input.
void handle_keys(ControlsState& state, ViewState& views, ViewDrags& drags);

// Mouse and Home on the view shown. surface is the map's filled height, as for
// seat_target. Returns the world point under the mouse, or nothing if the mouse
// is not over the 2D map.
std::optional<lm::WorldPoint> handle_view_input(ViewState& views, ViewDrags& drags,
                                                const lm::Field2D<double>& surface,
                                                const lm::MapRenderer& map,
                                                const FrameSize& frame);

// Readies the camera for a frame: fits it if it does not yet show this grid, and
// draws its target's height (views.target_level_m) with the exaggeration.
// surface is the filled height.
void update_camera(ViewState& views, const lm::Field2D<double>& surface,
                   const lm::MapRenderer& map, lm::ViewportPx viewport);
