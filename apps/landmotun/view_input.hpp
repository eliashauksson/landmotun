// The app's keys, and the mouse on the 2D map and the 3D view.
#pragma once

#include <optional>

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

// The character that a key press types on the user's keyboard, such as '+', which Dear
// ImGui's names for keys do not give: it is Shift+1 on a Swiss keyboard. The number pad's +
// and - count too. 0 for a key without one.
char typed_character(const SDL_KeyboardEvent& key);

// How often the keys that are known by their character were pressed since the last frame.
struct TypedKeys {
    int faster = 0;  // +
    int slower = 0;  // -
    int step = 0;    // full stop
};

// Counts a key press; not a repeat, with Ctrl or Alt held, or while a text field has the
// keyboard.
void count_typed_key(TypedKeys& typed, const SDL_KeyboardEvent& key);

// The keys that act in both views: Space, +, - and the full stop (bar.hpp), H (hides the
// controls), Esc (closes one thing), V (2D/3D), F12 (screenshot) and F1 (settings help).
// Home belongs to handle_view_input.
void handle_keys(ControlsState& state, ViewState& views, ViewDrags& drags,
                 const TypedKeys& typed);

// Mouse and Home on the view shown. Returns the world point under the mouse, or nothing
// if the mouse is not over the 2D map.
std::optional<lm::WorldPoint> handle_view_input(ViewState& views, ViewDrags& drags,
                                                const ControlsState& state,
                                                const lm::MapRenderer& map,
                                                const FrameSize& frame);
