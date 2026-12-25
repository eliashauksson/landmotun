// The app's keys, and the mouse on the 2D map and the 3D view.
#pragma once

#include <optional>
#include <string>

#include <SDL3/SDL.h>

#include "controls.hpp"
#include "core/view2d.hpp"
#include "render/map_view.hpp"

// The window as of this frame.
struct FrameSize {
    lm::ViewportPx viewport;  // in framebuffer pixels
    // Framebuffer pixels per window unit, which differ on a scaled display.
    double pixels_per_unit_x = 1.0;
    double pixels_per_unit_y = 1.0;
};

// Each wheel step zooms by this ratio; a touchpad sends fractions of a step.
inline constexpr double wheel_zoom_ratio = 1.1;

// The drags going on.
struct ViewDrags {
    bool flat = false;   // 2D, left button
    bool orbit = false;  // 3D, left button
    bool pan = false;    // 3D, right button
};

// Adds the character of a key press to typed if it is one that handle_keys knows: '+', '-'
// or '.'. Not for a repeat, with Ctrl or Alt held, or while a text field has the keyboard.
void note_typed_key(std::string& typed, const SDL_KeyboardEvent& key);

// The keys that act in both views: Space, +, - and the full stop (bar.hpp), H (hides the
// controls), Esc (closes one thing), V (2D/3D), N (north up), Home (whole map), F12
// (screenshot) and F1 (settings help). typed: the characters of note_typed_key since the last
// frame, in their order.
void handle_keys(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                 lm::ViewportPx viewport, const std::string& typed);

// The mouse on the view shown; ends the drags of the other. Returns the world point under the mouse, or nothing
// if the mouse is not over the 2D map.
std::optional<lm::WorldPoint> handle_view_input(ViewState& views, ViewDrags& drags,
                                                const ControlsState& state,
                                                const lm::MapRenderer& map,
                                                const FrameSize& frame);
