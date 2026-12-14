#include "view_camera.hpp"

#include <algorithm>

namespace {

// Where seat_target puts a target.
double seat_level(const lm::MapData& map, bool detail, lm::WorldPoint point) {
    return level_at(map, detail ? lm::detail_finest_level(map.elevation.dx()) : 0, point);
}

}  // namespace

lm::DetailSource detail_of(const lm::MapData& map) {
    return lm::detail_source(map.world, map.elevation, map.water->fill);
}

double level_at(const lm::MapData& map, int floor_level, lm::WorldPoint place) {
    return lm::drawn_level_at(detail_of(map), floor_level, place);
}

void seat_target(ViewState& views, const lm::MapData& map, bool detail) {
    views.target_level_m =
        seat_level(map, detail, {views.camera.target.x, views.camera.target.y});
}

void fit_camera(ViewState& views, const lm::MapData& map, bool detail,
                const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    // The ground at the map centre, where fit_orbit puts the target.
    const double level = seat_level(map, detail, lm::map_centre(extent));
    views.camera = lm::fit_orbit(
        extent, lm::drawn_heights(renderer, views.exaggeration),
        views.exaggeration * level,
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
    views.camera_fitted = true;
    views.target_level_m = level;
}

lm::OrbitLimits camera_limits(const ViewState& views, const lm::MapRenderer& renderer,
                              lm::ViewportPx viewport) {
    return lm::orbit_limits(
        renderer.extent(), lm::drawn_heights(renderer, views.exaggeration),
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
}

void update_camera(ViewState& views, const lm::MapData& map, bool detail,
                   const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, map, detail, renderer, viewport);
    }
    lm::OrbitCamera& camera = views.camera;
    camera.target.z = views.exaggeration * views.target_level_m;
    const lm::vec3 eye = lm::eye_position(camera);
    const double ground = level_at(map, detail ? std::min(views.drawn.near_level, 0) : 0,
                                   {eye.x, eye.y});
    camera.target.z += lm::eye_lift(camera, views.exaggeration * ground);
}
