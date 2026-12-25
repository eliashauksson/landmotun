// What the app's views look at, and where the 3D camera stands on the ground.
// map is always the map last uploaded.
#pragma once

#include <optional>

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "session/map_data.hpp"
#include "session/sim_thread.hpp"

enum class ViewMode { map_2d, terrain_3d };

// What is looked at, and from where. Of the 2D view and the 3D camera only the one shown
// moves; switch_view gives its place and size to the other.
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
};

// lm::drawn_level_at of the map: in true metres, on this level below 0, or of the cells
// from 0 up.
double level_at(const lm::MapData& map, int level, lm::WorldPoint place);

// The camera with its target at its own height (views.target_level_m), before it is raised over
// the ground. It stays the same until something moves the view.
lm::OrbitCamera seated_camera(const ViewState& views);

// The height at which 3D draws the ground at a place, with the exaggeration, as seen from the
// camera: on the level that its distance from the eye asks for (CHOICE, core/terrain_lod.hpp),
// or while tiles are missing on that of the patch drawn nearest to the eye, if that is coarser.
double drawn_height(const ViewState& views, const lm::MapData& map,
                    const lm::MapRenderer& renderer, lm::ViewportPx viewport,
                    lm::WorldPoint place);

// The ground that 3D draws at a pixel (y up), by THE PICK (core/view3d.hpp); nothing in the
// sky and beside the ground shown. It takes 0.4 to 34 ms, so not in every frame.
std::optional<lm::vec3> spot_at(const ViewState& views, const lm::MapData& map,
                                const lm::MapRenderer& renderer, lm::ViewportPx viewport,
                                double px, double py);

// Zooms the 3D camera, as drawn, by factor: about the spot (THE ZOOM, core/view3d.hpp), or to
// its target without one.
void zoom_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport, double factor, const std::optional<lm::vec3>& spot);

// THE ANCHOR: after a zoom about a spot the target usually hangs over or under the ground. This
// slides it along the line of sight to the ground in the middle of the screen, but only as deep
// as the eye's height allows (deepest_target). Eye and direction stay, so the picture does too.
// What is left between the target and the ground is kept in views.target_over_ground_m. With
// the sky in the middle the target stays where it is. Nothing if no zoom came before. Call it
// before whatever turns or moves the camera.
void anchor_target(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport);

// Sets views.target_level_m to views.target_over_ground_m over the drawn level of the ground
// under the camera's target, or at the mesh's nearest point for a target outside it: at the
// finest level there is with views.detail, else of the cells. The finest, since the target is
// set once and the coarser levels are soon gone.
void seat_target(ViewState& views, const lm::MapData& map);

// Points the camera at the whole map as drawn with views.exaggeration
// (lm::fit_orbit), with the target on the ground.
void fit_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                lm::ViewportPx viewport);

// Gives the views this camera, and seats its target if its place changed. Not else: a target
// left where it was would follow a run.
void move_camera(ViewState& views, const lm::OrbitCamera& moved, const lm::MapData& map);

// Shows the same place at the same size in the other view (THE SWITCH, core/view3d.hpp);
// nothing if mode is shown already. Fits the camera first if it has not been. A place that has
// changed in 2D is looked at on its ground.
void switch_view(ViewState& views, ViewMode mode, const lm::MapData& map,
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
// metres above the finest while tiles are missing.
void update_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport);

// What the next pictures of a run are to bring detail for (lm::SimThread::want_detail):
// the view of the frame just drawn, or nothing if it drew the cells alone by choice, in 2D
// or for want of room on the GPU.
std::optional<lm::WantedDetail> wanted_detail(const ViewState& views, lm::ViewportPx viewport);
