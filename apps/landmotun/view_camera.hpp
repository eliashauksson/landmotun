// What the app's views look at, and where the 3D camera stands on the ground.
// map is always the map last uploaded.
#pragma once

#include <optional>

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "flight_view.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "session/map_data.hpp"
#include "session/sim_thread.hpp"

enum class ViewMode { map_2d, terrain_3d };

// What is looked at, and from where. Of the 2D view and the 3D camera only the one shown
// moves; switch_view gives its place and size to the other. In flight 3D is seen from
// flight.camera, and neither moves.
struct ViewState {
    ViewMode mode = ViewMode::map_2d;
    lm::View2D flat;
    lm::OrbitCamera camera;
    double exaggeration = 2.0;  // 3D heights times this; 1 is true scale
    bool detail = true;         // whether 3D shows ground finer than the cells
    lm::Look look = lm::Look::scenic;  // how wide 3D draws rivers
    lm::DrawStats drawn;        // of the last 3D frame
    // The height of the 3D camera's target in true metres, before exaggeration,
    // taken from the ground there (seat_target). A run's pictures leave it
    // alone: a camera rising with the land would make the sea seem to sink. The wheel moves
    // it with the target (zoom_view).
    double target_level_m = 0.0;
    // What the zoom left between the target and the ground at the level of seat_target, true
    // metres. A pan, the detail switch and a new map on the same grid keep it.
    double target_over_ground_m = 0.0;
    bool zoomed = false;  // about a spot, and THE ANCHOR (anchor_target) has not followed yet
    bool camera_fitted = false;  // false until camera shows the current grid
    FlightView flight;
};

// What the 3D view is drawn from.
lm::EyeView shown_eye(const ViewState& views);

// lm::drawn_level_at of the map: in true metres, on this level below 0, or of the cells
// from 0 up.
double level_at(const lm::MapData& map, int level, lm::WorldPoint place);

// The camera with its target at its own height (views.target_level_m), before it is raised over
// the ground. It stays the same until something moves the view.
lm::OrbitCamera seated_camera(const ViewState& views);

// What the levels of the 3D ground depend on in this frame, with the floor at the cells.
lm::LodView lod_of(const ViewState& views, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport);

// The height at which 3D draws the ground at a place, with the exaggeration.
double drawn_height(const ViewState& views, const lm::MapData& map,
                    const lm::MapRenderer& renderer, lm::ViewportPx viewport,
                    lm::WorldPoint place);

// The ground that 3D draws at a pixel (y up), by THE PICK (core/view3d.hpp); nothing in the
// sky and beside the ground shown. It takes 0.4 to 34 ms, so not in every frame.
std::optional<lm::vec3> spot_at(const ViewState& views, const lm::MapData& map,
                                const lm::MapRenderer& renderer, lm::ViewportPx viewport,
                                double px, double py);

// The drawn level of the ground at a place, in true metres, at the finest level there is with
// views.detail, else of the cells, as also for want of room on the GPU; nothing beside the
// ground that 3D draws. It does not depend on the camera.
std::optional<double> ground_shown(const ViewState& views, const lm::MapData& map,
                                   const lm::MapRenderer& renderer, lm::WorldPoint place);

// Zooms the 3D camera, as drawn, by factor: about the spot (THE ZOOM, core/view3d.hpp), or to
// its target without one.
void zoom_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport, double factor, const std::optional<lm::vec3>& spot);

// What a drag by this many pixels does to the 3D view: it turns about the ground in the middle
// of the screen (THE ANCHOR, view_camera.cpp), or moves along the ground.
void turn_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport, double dx_px, double dy_px);
void pan_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
              lm::ViewportPx viewport, double dx_px, double dy_px);

// Sets views.target_level_m to views.target_over_ground_m over the drawn level of the ground
// under the camera's target, or at the mesh's nearest point for a target outside it: at the
// finest level there is with views.detail, else of the cells. The finest, since the target is
// set once and the coarser levels are soon gone.
void seat_target(ViewState& views, const lm::MapData& map);

// Points the camera at the whole map as drawn with views.exaggeration
// (lm::fit_orbit), with the target on the ground.
void fit_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                lm::ViewportPx viewport);

// Shows the same place at the same size in the other view (THE SWITCH, core/view3d.hpp);
// nothing if mode is shown already. Fits the camera first if it has not been. A place that has
// changed in 2D is looked at on its ground.
void switch_view(ViewState& views, ViewMode mode, const lm::MapData& map,
                 const lm::MapRenderer& renderer, lm::ViewportPx viewport);

// Points the camera at the ground at a place, looking along azimuth_deg from 25 degrees up and
// 2.5 km away, or as near that as the wheel can go.
void show_place(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                lm::ViewportPx viewport, lm::WorldPoint place, double azimuth_deg);

// To be called when views.exaggeration has just changed from before: other heights grow or sink
// about the ground in the middle of the screen (THE ANCHOR), as it was in the last picture.
void anchor_before_heights(ViewState& views, double before, const lm::MapData& map,
                           const lm::MapRenderer& renderer, lm::ViewportPx viewport);

// Turns the 3D camera to look north about the middle of the screen (THE ANCHOR). Nothing in 2D,
// where north is up.
void north_up(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
              lm::ViewportPx viewport);

// The whole map in the view shown.
void whole_map(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport);

// How near and far the wheel takes the camera from its target, on this map as drawn
// with views.exaggeration.
lm::OrbitLimits camera_limits(const ViewState& views, const lm::MapRenderer& renderer,
                              lm::ViewportPx viewport);

// Readies the camera for a frame: fits it if it does not yet show this grid, draws its
// target's height (views.target_level_m) with the exaggeration, and lifts it as far as
// its eye needs to stay above the ground (lm::lifted). That is the ground at the level
// of the patch drawn nearest to the eye in the last frame (views.drawn), which can be
// metres above the finest while tiles are missing. Nothing in 2D and in flight.
void update_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport);

// What the next pictures of a run are to bring detail for (lm::SimThread::want_detail):
// the view of the frame just drawn, or nothing if it drew the cells alone by choice, in 2D
// or for want of room on the GPU. Nothing in flight, where no picture comes.
std::optional<lm::WantedDetail> wanted_detail(const ViewState& views, lm::ViewportPx viewport);
