#include "view_camera.hpp"

namespace {

// Where seat_target puts a target.
double seat_level(const lm::MapData& map, bool detail, lm::WorldPoint point) {
    return level_at(map, detail ? lm::detail_finest_level(map.elevation.dx()) : 0, point);
}

// The camera with its target at its own height, before it is raised over the ground.
lm::OrbitCamera seated_camera(const ViewState& views) {
    lm::OrbitCamera camera = views.camera;
    camera.target.z = views.exaggeration * views.target_level_m;
    return camera;
}

}  // namespace

double level_at(const lm::MapData& map, int level, lm::WorldPoint place) {
    return lm::drawn_level_at(lm::detail_of(map), level, place);
}

void seat_target(ViewState& views, const lm::MapData& map) {
    views.target_level_m =
        seat_level(map, views.detail, {views.camera.target.x, views.camera.target.y});
}

void fit_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    // The ground at the map centre, where fit_orbit puts the target.
    const double level = seat_level(map, views.detail, lm::map_centre(extent));
    views.camera = lm::fit_orbit(
        extent, lm::drawn_heights(renderer, views.exaggeration),
        views.exaggeration * level,
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
    views.camera_fitted = true;
    views.target_level_m = level;
}

void move_camera(ViewState& views, const lm::OrbitCamera& moved, const lm::MapData& map) {
    const lm::vec3 before = views.camera.target;
    views.camera = moved;
    if (moved.target.x != before.x || moved.target.y != before.y) {
        seat_target(views, map);
    }
}

void switch_view(ViewState& views, ViewMode mode, const lm::MapData& map,
                 const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    if (mode == views.mode) {
        return;
    }
    views.mode = mode;
    if (!views.camera_fitted) {
        fit_camera(views, map, renderer, viewport);
    }
    if (mode == ViewMode::map_2d) {
        views.flat = lm::flat_from_orbit(views.camera, viewport);
        return;
    }
    move_camera(views,
                lm::orbit_from_flat(views.camera, views.flat,
                                    lm::shown_extent(renderer.extent()), viewport),
                map);
}

void north_up(ViewState& views) {
    if (views.mode == ViewMode::terrain_3d) {
        views.camera.azimuth_deg = 0.0;
    }
}

void whole_map(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport) {
    if (views.mode == ViewMode::map_2d) {
        views.flat = lm::fit_view(renderer.extent(), viewport);
    } else {
        fit_camera(views, map, renderer, viewport);
    }
}

lm::OrbitLimits camera_limits(const ViewState& views, const lm::MapRenderer& renderer,
                              lm::ViewportPx viewport) {
    return lm::orbit_limits(
        renderer.extent(), lm::drawn_heights(renderer, views.exaggeration),
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
}

void update_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, map, renderer, viewport);
    }
    views.camera =
        lm::lifted(seated_camera(views), lm::detail_of(map),
                   views.detail ? views.drawn.detail.near_level : 0, views.exaggeration);
}

std::optional<lm::WantedDetail> wanted_detail(const ViewState& views, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d || !views.detail || views.drawn.no_room_on_gpu) {
        return std::nullopt;
    }
    return lm::WantedDetail{.seen = {.camera = seated_camera(views),
                                     .viewport = viewport,
                                     .exaggeration = views.exaggeration},
                            .near_level = views.drawn.detail.near_level};
}
