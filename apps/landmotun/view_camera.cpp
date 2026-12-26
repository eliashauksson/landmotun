#include "view_camera.hpp"

#include <algorithm>
#include <utility>

#include "detail/tile.hpp"

namespace {

// Of the view after a flight.
constexpr double place_elevation_deg = 25.0;
constexpr double place_distance_m = 2500.0;

// The finest level there is on this grid with views.detail, else that of the cells.
int finest_level(const ViewState& views, double dx_m) {
    return views.detail ? lm::detail_finest_level(dx_m) : 0;
}

// Where seat_target puts a target.
double seat_level(const ViewState& views, const lm::MapData& map, lm::WorldPoint point) {
    return level_at(map, finest_level(views, map.elevation.dx()), point);
}

// The level of the patch drawn nearest to the eye in the last frame, which its height over the
// ground goes by; the cells' without detail.
int near_level(const ViewState& views) {
    return views.detail ? views.drawn.detail.near_level : 0;
}

// The drawn ground: on the level that CHOICE (core/terrain_lod.hpp) asks for at a place, or
// while tiles are missing on that of the patch drawn nearest to the eye, if that is coarser. It
// points into views and map.
lm::DrawnGround drawn_ground(const ViewState& views, const lm::MapData& map,
                             const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    lm::LodView lod = lod_of(views, renderer, viewport);
    lod.floor_level = std::min(near_level(views), 0);
    return [&views, &map, lod](lm::WorldPoint place) {
        return views.exaggeration * level_at(map, lm::chosen_level(lod, place), place);
    };
}

// The deepest target the eye's height over the ground allows (lm::deepest_target).
double deepest_target_of(const ViewState& views, const lm::MapData& map) {
    const lm::vec3 eye = lm::eye_position(views.camera);
    return lm::deepest_target(
        views.camera, views.exaggeration * level_at(map, near_level(views), {eye.x, eye.y}));
}

// Takes over the height that a zoom or a slide has given the target.
void keep_target_height(ViewState& views, const lm::MapData& map) {
    const lm::vec3& target = views.camera.target;
    views.target_level_m = target.z / views.exaggeration;
    views.target_over_ground_m =
        views.target_level_m - seat_level(views, map, {target.x, target.y});
}

// THE ANCHOR: after a zoom about a spot the target usually hangs over or under the ground. This
// slides it along the line of sight to the ground in the middle of the screen, but only as deep
// as the eye's height allows (deepest_target). Eye and direction stay, so the picture does too.
// What is left between the target and the ground is kept in views.target_over_ground_m. With
// the sky in the middle the target stays where it is. Nothing if no zoom came before. All that
// turns or moves the camera calls it first.
void anchor_target(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d || !views.zoomed) {
        return;
    }
    views.zoomed = false;
    if (const std::optional<lm::vec3> middle = spot_at(
            views, map, renderer, viewport, 0.5 * viewport.width, 0.5 * viewport.height)) {
        const double depth = lm::length(*middle - lm::eye_position(views.camera));
        lm::set_target_depth(views.camera, std::min(depth, deepest_target_of(views, map)));
    }
    keep_target_height(views, map);
}

// Gives the views this camera, and seats its target if its place changed. Not else: a target
// left where it was would follow a run.
void move_camera(ViewState& views, const lm::OrbitCamera& moved, const lm::MapData& map) {
    const lm::vec3 before = views.camera.target;
    views.camera = moved;
    if (moved.target.x != before.x || moved.target.y != before.y) {
        seat_target(views, map);
    }
}

// A camera of its own in place of the last one, with its target on the ground.
void put_camera(ViewState& views, const lm::OrbitCamera& camera, const lm::MapData& map) {
    views.camera = camera;
    views.camera_fitted = true;
    views.zoomed = false;
    views.target_over_ground_m = 0.0;
    seat_target(views, map);
}

}  // namespace

lm::EyeView shown_eye(const ViewState& views) {
    return in_flight(views) ? lm::EyeView(views.flight.camera) : lm::EyeView(views.camera);
}

lm::LodView lod_of(const ViewState& views, const lm::MapRenderer& renderer,
                   lm::ViewportPx viewport) {
    return lm::lod_view(views.camera, renderer.extent(),
                        lm::drawn_heights(renderer, views.exaggeration), viewport);
}

lm::OrbitCamera seated_camera(const ViewState& views) {
    lm::OrbitCamera camera = views.camera;
    camera.target.z = views.exaggeration * views.target_level_m;
    return camera;
}

double level_at(const lm::MapData& map, int level, lm::WorldPoint place) {
    return lm::drawn_level_at(lm::detail_of(map), level, place);
}

double drawn_height(const ViewState& views, const lm::MapData& map,
                    const lm::MapRenderer& renderer, lm::ViewportPx viewport,
                    lm::WorldPoint place) {
    return drawn_ground(views, map, renderer, viewport)(place);
}

std::optional<lm::vec3> spot_at(const ViewState& views, const lm::MapData& map,
                                const lm::MapRenderer& renderer, lm::ViewportPx viewport,
                                double px, double py) {
    // The mesh ends at the centres of the outermost cells shown.
    lm::MapExtent shown = lm::shown_extent(renderer.extent());
    --shown.nx;
    --shown.ny;
    shown.origin_x += 0.5 * shown.dx;
    shown.origin_y += 0.5 * shown.dx;
    const lm::HeightRange levels = lm::map_level_bound(
        {renderer.min_elevation_m(), renderer.max_elevation_m()}, shown.dx,
        finest_level(views, shown.dx), renderer.sea_level_m());
    return lm::pick_ground(
        views.camera, viewport, px, py, shown,
        {views.exaggeration * levels.min_m, views.exaggeration * levels.max_m},
        drawn_ground(views, map, renderer, viewport));
}

std::optional<double> ground_shown(const ViewState& views, const lm::MapData& map,
                                   const lm::MapRenderer& renderer, lm::WorldPoint place) {
    // The mesh ends at the centres of the outermost cells shown.
    const lm::MapExtent shown = lm::shown_extent(renderer.extent());
    const lm::vec3 low = lm::anchor_position(shown, {0, 0});
    const lm::vec3 high = lm::anchor_position(shown, {shown.nx - 1, shown.ny - 1});
    if (place.x < low.x || place.x > high.x || place.y < low.y || place.y > high.y) {
        return std::nullopt;
    }
    const int level =
        views.drawn.no_room_on_gpu ? 0 : finest_level(views, map.elevation.dx());
    return level_at(map, level, place);
}

void zoom_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport, double factor, const std::optional<lm::vec3>& spot) {
    const lm::OrbitLimits limits = camera_limits(views, renderer, viewport);
    if (!spot) {
        lm::zoom_orbit(views.camera, limits, factor);
        return;
    }
    lm::zoom_orbit_about(views.camera, limits, factor, *spot, deepest_target_of(views, map));
    keep_target_height(views, map);
    views.zoomed = true;
}

void turn_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
               lm::ViewportPx viewport, double dx_px, double dy_px) {
    anchor_target(views, map, renderer, viewport);
    lm::orbit_by_pixels(views.camera, viewport, dx_px, dy_px);
}

void pan_view(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
              lm::ViewportPx viewport, double dx_px, double dy_px) {
    anchor_target(views, map, renderer, viewport);
    lm::OrbitCamera panned = views.camera;
    lm::pan_orbit(panned, lm::shown_extent(renderer.extent()), viewport, dx_px, dy_px);
    move_camera(views, panned, map);
}

void seat_target(ViewState& views, const lm::MapData& map) {
    views.target_level_m =
        seat_level(views, map, {views.camera.target.x, views.camera.target.y}) +
        views.target_over_ground_m;
}

void fit_camera(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    // The ground at the map centre, where fit_orbit puts the target.
    const double level = seat_level(views, map, lm::map_centre(extent));
    put_camera(views,
               lm::fit_orbit(extent, lm::drawn_heights(renderer, views.exaggeration),
                             views.exaggeration * level,
                             static_cast<double>(viewport.width) /
                                 static_cast<double>(viewport.height)),
               map);
}

void switch_view(ViewState& views, ViewMode mode, const lm::MapData& map,
                 const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    if (mode == views.mode) {
        return;
    }
    anchor_target(views, map, renderer, viewport);
    views.mode = mode;
    if (!views.camera_fitted) {
        fit_camera(views, map, renderer, viewport);
    }
    if (mode == ViewMode::map_2d) {
        views.flat = lm::flat_from_orbit(views.camera, viewport);
        return;
    }
    const lm::OrbitCamera moved = lm::orbit_from_flat(
        views.camera, views.flat, lm::shown_extent(renderer.extent()), viewport);
    if (moved.target.x != views.camera.target.x || moved.target.y != views.camera.target.y) {
        views.target_over_ground_m = 0.0;
    }
    move_camera(views, moved, map);
}

void show_place(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
                lm::ViewportPx viewport, lm::WorldPoint place, double azimuth_deg) {
    const lm::OrbitLimits limits = camera_limits(views, renderer, viewport);
    put_camera(views,
               {.target = {place.x, place.y, 0.0},
                .azimuth_deg = lm::wrapped_azimuth(azimuth_deg),
                .elevation_deg = place_elevation_deg,
                .distance_m = std::clamp(place_distance_m, limits.min_distance_m,
                                         limits.max_distance_m)},
               map);
}

void anchor_before_heights(ViewState& views, double before, const lm::MapData& map,
                           const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    const double now = std::exchange(views.exaggeration, before);
    anchor_target(views, map, renderer, viewport);
    views.exaggeration = now;
}

void north_up(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer,
              lm::ViewportPx viewport) {
    if (views.mode == ViewMode::terrain_3d) {
        anchor_target(views, map, renderer, viewport);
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
    if (views.mode != ViewMode::terrain_3d || in_flight(views)) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, map, renderer, viewport);
    }
    views.camera =
        lm::lifted(seated_camera(views), lm::detail_of(map),
                   near_level(views), views.exaggeration);
}

std::optional<lm::WantedDetail> wanted_detail(const ViewState& views, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d || in_flight(views) || !views.detail ||
        views.drawn.no_room_on_gpu) {
        return std::nullopt;
    }
    return lm::WantedDetail{.seen = {.camera = seated_camera(views),
                                     .viewport = viewport,
                                     .exaggeration = views.exaggeration},
                            .near_level = views.drawn.detail.near_level};
}
