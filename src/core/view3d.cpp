#include "core/view3d.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>


namespace lm {
namespace {

constexpr double closest_cells = 2.0;
constexpr double furthest_of_fitted = 4.0;
constexpr double near_of_distance = 1.0 / 1000.0;

constexpr double radians(double degrees) { return degrees * std::numbers::pi / 180.0; }

double width_m(const MapExtent& map) { return static_cast<double>(map.nx) * map.dx; }
double height_m(const MapExtent& map) { return static_cast<double>(map.ny) * map.dx; }

// The distance from point to the furthest corner of the box around the map.
double furthest_corner(const MapExtent& map, HeightRange heights, vec3 point) {
    const auto further = [](double at, double low, double high) {
        return std::max(std::abs(at - low), std::abs(at - high));
    };
    return length(vec3{further(point.x, map.origin_x, map.origin_x + width_m(map)),
                       further(point.y, map.origin_y, map.origin_y + height_m(map)),
                       further(point.z, heights.min_m, heights.max_m)});
}

// A sphere of this radius about the target is wholly in view from this
// distance, in whichever direction the field of view is narrower.
double distance_to_show(double radius, double aspect) {
    const double half_vertical = radians(orbit_fovy_deg) / 2.0;
    const double half_horizontal = std::atan(std::tan(half_vertical) * aspect);
    return radius / std::sin(std::min(half_vertical, half_horizontal));
}

// The part of a line, by the distance along it.
struct Reach {
    double from = 0.0;
    double to = std::numeric_limits<double>::infinity();
};

// Keeps the part of the line start + s * direction that is from low to high.
void clip(Reach& reach, double start, double direction, double low, double high) {
    if (direction == 0.0) {
        if (start < low || start > high) {
            reach.to = -1.0;
        }
        return;
    }
    const double a = (low - start) / direction;
    const double b = (high - start) / direction;
    reach.from = std::max(reach.from, std::min(a, b));
    reach.to = std::min(reach.to, std::max(a, b));
}

constexpr double pick_step_of_distance = 0.01;
constexpr double pick_least_step_m = 1.0;
constexpr double pick_most_step_cells = 0.5;
constexpr double pick_error_m = 0.005;

// behind_ground, in cells: what is left out at the point, and the step.
constexpr double hidden_from_cells = 1.5;
constexpr double hidden_step_cells = 0.5;

// Moves the target to this point, or to the nearest one between the first and last cell
// centres of map. A target that is beside them already may stay there, but goes no further
// out. Its height stays.
void put_target(OrbitCamera& camera, const MapExtent& map, WorldPoint at) {
    const auto within = [&map](double wanted, double now, double origin, double size) {
        return std::clamp(wanted, std::min(origin + 0.5 * map.dx, now),
                          std::max(origin + size - 0.5 * map.dx, now));
    };
    camera.target.x = within(at.x, camera.target.x, map.origin_x, width_m(map));
    camera.target.y = within(at.y, camera.target.y, map.origin_y, height_m(map));
}

}  // namespace

int mesh_vertices(int n, int stride) {
    // One more than the number of steps from cell 0 to cell n - 1, rounded up.
    return (n - 1 + stride - 1) / stride + 1;
}

int mesh_vertex_cell(int k, int n, int stride) { return std::min(k * stride, n - 1); }

vec3 mesh_normal(const Field2D<double>& z, int i, int j, int stride, double exaggeration) {
    const int west = std::max(i - stride, 0);
    const int east = std::min(i + stride, z.nx() - 1);
    const int south = std::max(j - stride, 0);
    const int north = std::min(j + stride, z.ny() - 1);
    // Where east == west, the difference above it is 0, so any divisor will do.
    const auto divisor = [&](int cells) {
        return 4.0 * static_cast<double>(std::max(cells, 1)) * z.dx();
    };
    const double p = ((z(east, north) + 2.0 * z(east, j) + z(east, south)) -
                      (z(west, north) + 2.0 * z(west, j) + z(west, south))) /
                     divisor(east - west);
    const double q = ((z(west, north) + 2.0 * z(i, north) + z(east, north)) -
                      (z(west, south) + 2.0 * z(i, south) + z(east, south))) /
                     divisor(north - south);
    return normalize(vec3{-exaggeration * p, -exaggeration * q, 1.0});
}

vec2 mesh_slopes(const Field2D<double>& z, int i, int j, int stride) {
    // The normal of the true surface is (-dz/dx, -dz/dy, 1), normalised.
    const vec3 normal = mesh_normal(z, i, j, stride, 1.0);
    return {-normal.x / normal.z, -normal.y / normal.z};
}

double water_value(double lake_depth_m, bool sea) { return sea ? water_sea : lake_depth_m; }

double drawn_level(double z_m, double water, double sea_m) {
    return water < 0.0 ? sea_m : z_m + water;
}

double vertex_water_depth(const Field2D<double>& z, const Field2D<double>& water, int column,
                          int row, int stride, double sea_m) {
    const int i = mesh_vertex_cell(column, z.nx(), stride);
    const int j = mesh_vertex_cell(row, z.ny(), stride);
    const double ground = z(i, j);
    if (water(i, j) != 0.0) {
        return drawn_level(ground, water(i, j), sea_m) - ground;
    }
    double level = ground;
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            // The neighbouring MESH vertices: at the far edge the last step can
            // be shorter than the stride, so cell - stride need not be one.
            // mesh_vertex_cell clamps beyond the last vertex.
            const int ni = mesh_vertex_cell(std::max(column + dc, 0), z.nx(), stride);
            const int nj = mesh_vertex_cell(std::max(row + dr, 0), z.ny(), stride);
            // Only water pulls the level down: dry ground falling away, as
            // beyond a lake's rim, does not.
            if (water(ni, nj) != 0.0) {
                level = std::min(level, drawn_level(z(ni, nj), water(ni, nj), sea_m));
            }
        }
    }
    return level - ground;
}

double shown_height(double z_m, double exaggeration, double sea_m) {
    return std::max(z_m, sea_m) * exaggeration;
}

HeightRange height_range(const Field2D<double>& z) {
    const auto [low, high] = std::minmax_element(z.values().begin(), z.values().end());
    return {*low, *high};
}

HeightRange shown_heights(HeightRange elevations, double exaggeration, double sea_m) {
    return {shown_height(elevations.min_m, exaggeration, sea_m),
            shown_height(elevations.max_m, exaggeration, sea_m)};
}

MapExtent shown_extent(const MapExtent& map) {
    const int most = std::min(map.nx, map.ny) / 32;
    const int hidden = static_cast<int>(
        std::min(std::round(hidden_edge_m / map.dx), static_cast<double>(most)));
    return {.nx = map.nx - 2 * hidden,
            .ny = map.ny - 2 * hidden,
            .dx = map.dx,
            .origin_x = map.origin_x + hidden * map.dx,
            .origin_y = map.origin_y + hidden * map.dx};
}

WorldPoint map_centre(const MapExtent& map) {
    return {map.origin_x + 0.5 * width_m(map), map.origin_y + 0.5 * height_m(map)};
}

vec3 eye_position(const OrbitCamera& camera) {
    const double azimuth = radians(camera.azimuth_deg);
    const double elevation = radians(camera.elevation_deg);
    const double along_ground = camera.distance_m * std::cos(elevation);
    // The camera looks along (sin, cos), so it stands the other way.
    return camera.target + vec3{-along_ground * std::sin(azimuth),
                                -along_ground * std::cos(azimuth),
                                camera.distance_m * std::sin(elevation)};
}

CameraBasis camera_basis(const OrbitCamera& camera) {
    // Read from the view matrix itself, whose rows are right, up and -forward,
    // so that the two cannot disagree.
    const mat4 view = look_at(eye_position(camera), camera.target, {0.0, 0.0, 1.0});
    const auto row = [&](int r) { return vec3{view.at(r, 0), view.at(r, 1), view.at(r, 2)}; };
    return {row(2) * -1.0, row(0), row(1)};
}

double ground_value(GroundColour colour, const std::array<double, 4>& corners, vec2 within) {
    if (colour == GroundColour::area) {
        return corners[(within.x < 0.5 ? 0u : 1u) + (within.y < 0.5 ? 0u : 2u)];
    }
    return std::lerp(std::lerp(corners[0], corners[1], within.x),
                     std::lerp(corners[2], corners[3], within.x), within.y);
}

double hard_share(double value, double change) {
    // The least change keeps a value that is the same all over the pixel from dividing by 0.
    return std::clamp((value - 0.5) / std::max(change, 1e-6) + 0.5, 0.0, 1.0);
}

double value_change(const std::array<double, 4>& corners, vec2 within, vec2 across, vec2 up) {
    const vec2 slope{std::lerp(corners[1] - corners[0], corners[3] - corners[2], within.y),
                     std::lerp(corners[2] - corners[0], corners[3] - corners[1], within.x)};
    return std::abs(dot(slope, across)) + std::abs(dot(slope, up));
}

double haze_amount(double distance_m, double height_a_m, double height_b_m) {
    if (!(std::isfinite(distance_m) && distance_m >= 0.0 && std::isfinite(height_a_m) &&
          std::isfinite(height_b_m))) {
        throw std::invalid_argument(
            "haze_amount: the distance must be finite and not negative, the heights finite");
    }
    // From the lower end, so that the exponential below cannot overflow.
    const double low = std::min(height_a_m, height_b_m);
    const double x = std::abs(height_a_m - height_b_m) / haze_scale_height_m;
    // The mean density along the line, relative to that at its lower end.
    const double mean = x > 0.0 ? -std::expm1(-x) / x : 1.0;
    const double depth =
        distance_m / haze_distance_m * std::exp(-low / haze_scale_height_m) * mean;
    return -std::expm1(-depth);
}

EyeView::EyeView(const OrbitCamera& camera)
    : position(eye_position(camera)),
      basis(camera_basis(camera)),
      near_m(near_distance(camera)),
      anchor_at{camera.target.x, camera.target.y} {}

CameraBasis level_axes(double heading_deg, double pitch_deg) {
    const double heading = radians(heading_deg);
    const double pitch = radians(pitch_deg);
    const double s = std::sin(heading);
    const double c = std::cos(heading);
    return {.forward = {s * std::cos(pitch), c * std::cos(pitch), std::sin(pitch)},
            .right = {c, -s, 0.0},
            .up = {-s * std::sin(pitch), -c * std::sin(pitch), std::cos(pitch)}};
}

EyeView::EyeView(const FreeCamera& camera)
    : position(camera.eye),
      basis(camera.axes),
      near_m(free_near_m),
      anchor_at{camera.eye.x, camera.eye.y} {}

PixelBox shown_box(const EyeView& eye, ViewportPx viewport, vec3 centre, double radius_m) {
    const vec3 from_eye = centre - eye.position;
    const double depth = dot(from_eye, eye.basis.forward);
    if (depth + radius_m <= eye.near_m) {
        return {};
    }
    const double nearest = depth - radius_m;
    if (nearest <= eye.near_m) {
        return {.left = 0, .bottom = 0, .right = viewport.width, .top = viewport.height};
    }
    const double px = 0.5 * viewport.height / std::tan(0.5 * radians(orbit_fovy_deg));
    // Of the box around the ball, whose sides lie along the picture's.
    const auto first = [&](double at, int size) {
        const double low = at - radius_m;
        const double seen = low / (low < 0.0 ? nearest : depth + radius_m);
        return static_cast<int>(std::clamp(std::floor(0.5 * size + px * seen) - 1.0, 0.0,
                                           static_cast<double>(size)));
    };
    const double x = dot(from_eye, eye.basis.right);
    const double y = dot(from_eye, eye.basis.up);
    return {.left = first(x, viewport.width),
            .bottom = first(y, viewport.height),
            .right = viewport.width - first(-x, viewport.width),
            .top = viewport.height - first(-y, viewport.height)};
}

OrbitCamera fit_orbit(const MapExtent& map, HeightRange heights, double ground_z_m,
                      double aspect) {
    const WorldPoint centre = map_centre(map);
    OrbitCamera camera;
    camera.target = {centre.x, centre.y, ground_z_m};
    camera.distance_m = distance_to_show(furthest_corner(map, heights, camera.target), aspect);
    return camera;
}

OrbitLimits orbit_limits(const MapExtent& map, HeightRange heights, double aspect) {
    const double middle_z = 0.5 * (heights.min_m + heights.max_m);
    const double fitted = fit_orbit(map, heights, middle_z, aspect).distance_m;
    return {std::min({closest_distance_m, closest_cells * map.dx, fitted}),
            furthest_of_fitted * fitted};
}

void zoom_orbit(OrbitCamera& camera, OrbitLimits limits, double factor) {
    if (!(std::isfinite(factor) && factor > 0.0)) {
        throw std::invalid_argument("zoom_orbit: factor must be finite and positive");
    }
    const double old_distance = camera.distance_m;
    camera.distance_m =
        std::clamp(old_distance / factor, std::min(limits.min_distance_m, old_distance),
                   std::max(limits.max_distance_m, old_distance));
}

vec3 pixel_ray(const OrbitCamera& camera, ViewportPx viewport, double px, double py) {
    const CameraBasis basis = camera_basis(camera);
    const double pixel = orbit_metres_per_pixel(1.0, viewport);
    const double x = (px - 0.5 * viewport.width) * pixel;
    const double y = (py - 0.5 * viewport.height) * pixel;
    return normalize(basis.forward + x * basis.right + y * basis.up);
}

std::optional<vec2> pixel_of(const OrbitCamera& camera, ViewportPx viewport, vec3 point) {
    const CameraBasis basis = camera_basis(camera);
    const vec3 from_eye = point - eye_position(camera);
    const double depth = dot(from_eye, basis.forward);
    if (!(depth > 0.0)) {
        return std::nullopt;
    }
    const double pixel_m = orbit_metres_per_pixel(depth, viewport);
    return vec2{0.5 * viewport.width + dot(from_eye, basis.right) / pixel_m,
                0.5 * viewport.height + dot(from_eye, basis.up) / pixel_m};
}

std::optional<vec3> pick_ground(const OrbitCamera& camera, ViewportPx viewport, double px,
                                double py, const MapExtent& map, HeightRange heights,
                                const DrawnGround& ground) {
    const vec3 eye = eye_position(camera);
    const vec3 ray = pixel_ray(camera, viewport, px, py);
    const auto point = [&](double s) { return eye + s * ray; };
    const auto above_ground = [&](double s) {
        const vec3 at = point(s);
        return at.z > ground({at.x, at.y});
    };
    Reach reach;
    clip(reach, eye.x, ray.x, map.origin_x, map.origin_x + width_m(map));
    clip(reach, eye.y, ray.y, map.origin_y, map.origin_y + height_m(map));
    // Down to the highest ground at once, where the ray is above it whatever the rounding says.
    // Not up to the lowest: a sample below that ends it.
    bool above = false;
    if (eye.z > heights.max_m) {
        if (ray.z >= 0.0) {
            return std::nullopt;
        }
        const double to_highest = (heights.max_m - eye.z) / ray.z;
        above = to_highest >= reach.from;
        reach.from = std::max(reach.from, to_highest);
    }
    if (!(reach.from < reach.to)) {
        return std::nullopt;
    }
    double before = reach.from;
    above = above || above_ground(before);
    if (!above && before == 0.0) {
        return std::nullopt;
    }
    while (before < reach.to) {
        const double step =
            std::min(std::max(pick_step_of_distance * before, pick_least_step_m),
                     pick_most_step_cells * map.dx);
        double after = std::min(before + step, reach.to);
        const bool still_above = above_ground(after);
        if (above && !still_above) {
            while (after - before > pick_error_m) {
                const double middle = 0.5 * (before + after);
                (above_ground(middle) ? before : after) = middle;
            }
            return point(after);
        }
        const double z = point(after).z;
        if ((ray.z >= 0.0 && z > heights.max_m) || (ray.z <= 0.0 && z < heights.min_m)) {
            return std::nullopt;
        }
        above = still_above;
        before = after;
    }
    return std::nullopt;
}

bool behind_ground(const OrbitCamera& camera, vec3 point, const MapExtent& map,
                   double highest_m, const DrawnGround& ground) {
    const vec3 to_eye = eye_position(camera) - point;
    const double distance = length(to_eye);
    for (double s = hidden_from_cells * map.dx; s < distance; s += hidden_step_cells * map.dx) {
        const vec3 at = point + (s / distance) * to_eye;
        if (at.z > highest_m || !cell_at(map, {at.x, at.y})) {
            return false;
        }
        if (at.z <= ground({at.x, at.y})) {
            return true;
        }
    }
    return false;
}

void set_target_depth(OrbitCamera& camera, double depth_m) {
    if (!(std::isfinite(depth_m) && depth_m > 0.0)) {
        throw std::invalid_argument("set_target_depth: the depth must be finite and above 0");
    }
    const vec3 eye = eye_position(camera);
    camera.target = eye + (depth_m / camera.distance_m) * (camera.target - eye);
    camera.distance_m = depth_m;
}

double deepest_target(const OrbitCamera& camera, double ground_under_eye_m) {
    const double height = eye_position(camera).z - ground_under_eye_m;
    return std::max(camera.distance_m, height / (eye_clearance_of_near * near_of_distance));
}

void zoom_orbit_about(OrbitCamera& camera, OrbitLimits limits, double factor, vec3 spot,
                      double deepest_m) {
    const double spot_depth =
        dot(spot - eye_position(camera), camera_basis(camera).forward);
    const double depth = std::max(camera.distance_m, std::min(spot_depth, deepest_m));
    OrbitCamera zoomed = camera;
    if (depth != camera.distance_m) {
        set_target_depth(zoomed, depth);
    }
    zoom_orbit(zoomed, limits, factor);
    // The directions stay, so moving the target by the distances' ratio moves the eye by it too.
    zoomed.target = spot + (zoomed.distance_m / depth) * (zoomed.target - spot);
    camera = zoomed;
}

double wrapped_azimuth(double azimuth_deg) {
    double azimuth = std::fmod(azimuth_deg, 360.0);
    if (azimuth < 0.0) {
        azimuth += 360.0;
    }
    // A tiny negative value rounds to exactly 360 when 360 is added.
    return azimuth < 360.0 ? azimuth : 0.0;
}

void orbit_by_pixels(OrbitCamera& camera, ViewportPx viewport, double dx_px, double dy_px) {
    camera.azimuth_deg = wrapped_azimuth(camera.azimuth_deg +
                                         360.0 * dx_px / static_cast<double>(viewport.width));
    // Dragging down (dy < 0) tips the map towards the viewer: more from above.
    camera.elevation_deg = std::clamp(
        camera.elevation_deg - 180.0 * dy_px / static_cast<double>(viewport.height),
        orbit_min_elevation_deg, orbit_max_elevation_deg);
}

double eye_lift(const EyeView& eye, double ground_under_eye_m) {
    const double clearance = std::max(eye_clearance_m, eye_clearance_of_near * eye.near_m);
    return std::max(ground_under_eye_m + clearance - eye.position.z, 0.0);
}

double orbit_metres_per_pixel(double distance_m, ViewportPx viewport) {
    return 2.0 * distance_m * std::tan(radians(orbit_fovy_deg) / 2.0) /
           static_cast<double>(viewport.height);
}

void pan_orbit(OrbitCamera& camera, const MapExtent& map, ViewportPx viewport, double dx_px,
               double dy_px) {
    const double metres_per_pixel = orbit_metres_per_pixel(camera.distance_m, viewport);
    const double azimuth = radians(camera.azimuth_deg);
    const double s = std::sin(azimuth);
    const double c = std::cos(azimuth);
    // Right is (cos, -sin), forward (sin, cos). The ground moves with the
    // mouse, so the target moves the other way.
    const double x = camera.target.x - (c * dx_px + s * dy_px) * metres_per_pixel;
    const double y = camera.target.y - (-s * dx_px + c * dy_px) * metres_per_pixel;
    put_target(camera, map, {x, y});
}

View2D flat_from_orbit(const OrbitCamera& camera, ViewportPx viewport) {
    return {.centre_x = camera.target.x,
            .centre_y = camera.target.y,
            .metres_per_pixel = orbit_metres_per_pixel(camera.distance_m, viewport)};
}

OrbitCamera orbit_from_flat(OrbitCamera camera, const View2D& view, const MapExtent& map,
                            ViewportPx viewport) {
    put_target(camera, map, {view.centre_x, view.centre_y});
    // A pixel's size grows in proportion to the distance.
    camera.distance_m = view.metres_per_pixel / orbit_metres_per_pixel(1.0, viewport);
    return camera;
}

vec2 north_on_screen(double azimuth_deg) {
    const double azimuth = radians(azimuth_deg);
    return {-std::sin(azimuth), std::cos(azimuth)};
}

double near_distance(const OrbitCamera& camera) { return camera.distance_m * near_of_distance; }

CellIndex anchor_cell(const MapExtent& map, WorldPoint point) {
    // Clamped as a double, so that a distant point cannot overflow an int.
    const auto cell = [&](double at, double origin, int n) {
        return static_cast<int>(std::clamp(std::floor((at - origin) / map.dx), 0.0,
                                           static_cast<double>(n - 1)));
    };
    return {cell(point.x, map.origin_x, map.nx), cell(point.y, map.origin_y, map.ny)};
}

vec3 anchor_position(const MapExtent& map, CellIndex cell) {
    return {map.origin_x + (cell.i + 0.5) * map.dx, map.origin_y + (cell.j + 0.5) * map.dx, 0.0};
}

mat4 view_projection(const EyeView& eye, double aspect, vec3 anchor) {
    const mat4 projection = perspective_reversed(radians(orbit_fovy_deg), aspect, eye.near_m);
    const mat4 view =
        view_from_axes(eye.position, eye.basis.forward, eye.basis.right, eye.basis.up);
    return projection * view * translation(anchor);
}

}  // namespace lm
