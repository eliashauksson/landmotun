// What the app's views look at, and where the 3D camera stands on the ground.
// detail is whether the ground finer than the cells is drawn (shows_detail,
// controls.hpp), and map the map last uploaded.
#pragma once

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "session/map_data.hpp"

enum class ViewMode { map_2d, terrain_3d };

// What is looked at, and from where. The 2D view and the 3D camera are kept
// apart, so switching does not move either.
struct ViewState {
    ViewMode mode = ViewMode::map_2d;
    lm::View2D flat;
    lm::OrbitCamera camera;
    double exaggeration = 2.0;  // 3D heights times this; 1 is true scale
    bool detail = true;         // whether 3D shows ground finer than the cells
    lm::DrawStats drawn;        // of the last 3D frame
    // The height of the 3D camera's target in true metres, before exaggeration,
    // taken from the ground there (seat_target). A run's pictures leave it
    // alone: a camera rising with the land would make the sea seem to sink.
    double target_level_m = 0.0;
    bool camera_fitted = false;  // false until camera shows the current grid
};

// What the map's finer ground is made from.
lm::DetailSource detail_of(const lm::MapData& map);

// lm::drawn_level_at of the map: in true metres, on this level below 0, or of the cells
// for 0.
double level_at(const lm::MapData& map, int floor_level, lm::WorldPoint place);

// Sets views.target_level_m to the drawn level of the ground under the camera's target,
// or at the mesh's nearest point for a target outside it: at the finest level there is
// with detail, else of the cells. The finest, since the target is set once and the
// coarser levels are soon gone.
void seat_target(ViewState& views, const lm::MapData& map, bool detail);

// Points the camera at the whole map as drawn with views.exaggeration
// (lm::fit_orbit), with the target on the ground, as seat_target puts it.
void fit_camera(ViewState& views, const lm::MapData& map, bool detail,
                const lm::MapRenderer& renderer, lm::ViewportPx viewport);

// How near and far the wheel takes the camera from its target, on this map as drawn
// with views.exaggeration.
lm::OrbitLimits camera_limits(const ViewState& views, const lm::MapRenderer& renderer,
                              lm::ViewportPx viewport);

// Readies the camera for a frame: fits it if it does not yet show this grid, draws its
// target's height (views.target_level_m) with the exaggeration, and lifts it as far as
// its eye needs to stay above the ground (lm::eye_lift). That is the ground at the level
// of the patch drawn nearest to the eye in the last frame (views.drawn), which can be
// metres above the finest while tiles are missing.
void update_camera(ViewState& views, const lm::MapData& map, bool detail,
                   const lm::MapRenderer& renderer, lm::ViewportPx viewport);
