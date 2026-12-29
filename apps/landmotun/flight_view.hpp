// Flying over the land in 3D. "Fly" (view_group.hpp) or F, then a click on the ground, starts a
// flight above that place, in the small plane or the jet: the cards beside "Fly" (plane_choice.hpp)
// and the keys 1 and 2 choose until it begins. A, D, W, S, Q and E steer, the up and down arrows
// set the motor, and Esc ends it. The mouse does nothing. How a plane flies and the numbers that
// decide how it feels are in core/flight.hpp, the planes' shapes in models/plane.py and
// models/jet.py. A flight runs in the mode
// ViewMode::terrain_3d with a camera of its own; the orbit camera waits.
//
// The start waits for the step in progress and its picture, and the run stays paused in flight,
// so no picture of a run moves the ground under the plane.
#pragma once

#include <optional>
#include <string>

#include <SDL3/SDL.h>

#include "core/flight.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/map_view.hpp"

struct ControlsState;
struct ViewState;

enum class FlightPhase {
    off,
    choosing,  // a click says where to start
    waiting,   // for the step in progress
    flying,
    crashed,  // the message shows, then it flies again
};

struct FlightView {
    FlightPhase phase = FlightPhase::off;
    const lm::PlaneKind* chosen = &lm::small_plane;  // what the next flight is flown in
    lm::WorldPoint start;
    double start_heading_rad = 0.0;
    lm::Flight plane;
    double propeller_rad = 0.0;  // its angle
    std::optional<double> ground_m;  // under the plane; nothing beside the land
    double message_left_s = 0.0;  // of the message after a crash
    lm::FreeCamera camera;
    // Where the eye will be a little later with the keys held now (lm::camera_ahead): the ground's
    // tiles are made for it in time. Nothing unless the plane flies.
    std::optional<lm::FreeCamera> ahead;
    lm::HeldKeys keys;    // held now (handle_keys)
    bool paused = false;  // the window has no focus
    std::string line;     // what flight_line drew last
};

// Flying, or in the message after a crash.
bool in_flight(const ViewState& views);

// A start is chosen or waited for: the time to choose the plane.
bool before_flight(const ViewState& views);

// "Fly" and F: a start is to be chosen, or no longer.
void toggle_flight_choice(ControlsState& state, ViewState& views);

// No start is chosen or waited for any more. Nothing in flight.
void give_up_start(ControlsState& state, ViewState& views);

// While a start is being chosen: starts there, heading the way the view looks, once the run has
// stopped. Nothing for a place that 3D does not draw.
void choose_start(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                  lm::WorldPoint place);

// Ends a flight with the normal 3D view of the land ahead, and gives up a start.
void leave_flight(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                  lm::ViewportPx viewport);

// Once a frame, after the keys: starts a flight that waited, and moves the plane and its camera
// on. A page that is open ends it.
void fly_on(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
            lm::ViewportPx viewport, SDL_Window* window);

// What is drawn over the picture in flight, in place of the controls: the line at the bottom,
// recorded as "bar", and after a crash the message, recorded as "crash".
void flight_line(ControlsState& state, ViewState& views);

// How the plane is called in a sentence, and how fast a flight in it starts, to 10 km/h.
std::string plane_text(const lm::PlaneKind& kind);
std::string speed_text(const lm::PlaneKind& kind);

// At the mouse, while a start is chosen or waited for.
void flight_tooltip(const ViewState& views);
