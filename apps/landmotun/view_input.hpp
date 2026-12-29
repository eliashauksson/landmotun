// The app's keys, and the mouse on the 2D map and the 3D view.
#pragma once

#include <optional>
#include <string>

#include <SDL3/SDL.h>

#include "controls.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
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

// A press that moves this far, in window units, before its release is a drag; one that does not
// is a click.
inline constexpr float drag_starts_px = 4.0f;

// A press on the map with one button, until its release.
struct Press {
    bool down = false;
    bool moved = false;  // as far as drag_starts_px: it is a drag
    ImVec2 followed;     // the mouse's place up to which the view has followed it
};

// The spot on the ground that the wheel zooms to in 3D. It is looked for once and kept while the
// mouse, the window's size and the camera stand still but for the wheel.
struct WheelSpot {
    std::optional<lm::vec3> spot;  // nothing: there is no ground under the mouse
    lm::vec2 mouse;  // mouse_pixel
    lm::ViewportPx viewport;
    lm::OrbitCamera camera;  // seated_camera after the last step of the wheel
};

// What the mouse is doing with the view.
struct ViewDrags {
    Press flat;   // 2D, left button
    Press orbit;  // 3D, left button
    Press pan;    // 3D, right button
    std::optional<WheelSpot> wheel;  // to be reset when a new map is shown
};

// The mouse position in View2D's framebuffer pixels (y up), or nothing while the mouse is
// outside the window. ImGui reports it in window units with y down.
std::optional<lm::vec2> mouse_pixel(const FrameSize& frame);

// Adds the character of a key press to typed if it is one that handle_keys knows: '+', '-',
// '.', '1' or '2'. Not for a repeat, with Ctrl or Alt held, or while a text field has the
// keyboard.
void note_typed_key(std::string& typed, const SDL_KeyboardEvent& key);

// The keys that act in both views: Space, +, - and the full stop (bar.hpp), H (hides the
// controls), Esc (closes one thing), V (2D/3D), N (north up), Home (whole map), F12 (picture),
// F1 (help), F3 (the numbers), F (a flight, flight_view.hpp) and Ctrl+S (saves the world). In
// flight only Esc, F12, and A, D, W, S, Q, E and the up and down arrows, which fly the plane. On a
// page only Esc and F1, and on that of worlds also F12 and Ctrl+S. typed: the characters of
// note_typed_key since the last frame, in their order.
void handle_keys(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                 lm::ViewportPx viewport, const std::string& typed);

// The mouse on the view shown; ends the drags of the other. Drags move or turn it, the wheel
// zooms to the mouse, and a click on the ground pins the card there (probe_card.hpp) or says where
// a flight starts, but not while the controls are hidden. In flight it does nothing
// and the pointer is hidden. Nothing while a page is open.
void handle_view_input(ViewState& views, ViewDrags& drags, ControlsState& state,
                       const lm::MapRenderer& map, const FrameSize& frame);
