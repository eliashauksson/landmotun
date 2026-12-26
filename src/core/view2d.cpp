#include "core/view2d.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lm {

namespace {

constexpr double closest_pixels_per_cell = 256.0;
constexpr double furthest_zoom_out = 8.0;  // times the fitted scale

double fitted_scale(const MapExtent& map, ViewportPx viewport) {
    const double width_m = static_cast<double>(map.nx) * map.dx;
    const double height_m = static_cast<double>(map.ny) * map.dx;
    // The axis that needs more metres in each pixel decides.
    return std::max(width_m / static_cast<double>(viewport.width),
                    height_m / static_cast<double>(viewport.height));
}

}  // namespace

MapExtent map_extent(const Field2D<double>& z) {
    return {z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y()};
}

std::optional<CellIndex> cell_at(const MapExtent& map, WorldPoint point) {
    const double i = std::floor((point.x - map.origin_x) / map.dx);
    const double j = std::floor((point.y - map.origin_y) / map.dx);
    // Compared as doubles, so a point far away never overflows an int. A NaN
    // fails every comparison.
    if (!(i >= 0.0 && i < static_cast<double>(map.nx) && j >= 0.0 &&
          j < static_cast<double>(map.ny))) {
        return std::nullopt;
    }
    return CellIndex{static_cast<int>(i), static_cast<int>(j)};
}

View2D fit_view(const MapExtent& map, ViewportPx viewport) {
    View2D view;
    view.centre_x = map.origin_x + 0.5 * static_cast<double>(map.nx) * map.dx;
    view.centre_y = map.origin_y + 0.5 * static_cast<double>(map.ny) * map.dx;
    view.metres_per_pixel = fitted_scale(map, viewport);
    return view;
}

WorldPoint pixel_to_world(const View2D& view, ViewportPx viewport, double px, double py) {
    return {view.centre_x +
                (px - 0.5 * static_cast<double>(viewport.width)) * view.metres_per_pixel,
            view.centre_y +
                (py - 0.5 * static_cast<double>(viewport.height)) * view.metres_per_pixel};
}

vec2 world_to_pixel(const View2D& view, ViewportPx viewport, WorldPoint point) {
    return {0.5 * static_cast<double>(viewport.width) +
                (point.x - view.centre_x) / view.metres_per_pixel,
            0.5 * static_cast<double>(viewport.height) +
                (point.y - view.centre_y) / view.metres_per_pixel};
}

void pan_by_pixels(View2D& view, double dx_px, double dy_px) {
    // The picture moves one way, so the point at the middle moves the other.
    view.centre_x -= dx_px * view.metres_per_pixel;
    view.centre_y -= dy_px * view.metres_per_pixel;
}

ScaleLimits scale_limits(const MapExtent& map, ViewportPx viewport) {
    const double fitted = fitted_scale(map, viewport);
    ScaleLimits limits;
    limits.min_metres_per_pixel = std::min(map.dx / closest_pixels_per_cell, fitted);
    limits.max_metres_per_pixel = furthest_zoom_out * fitted;
    return limits;
}

void zoom_about(View2D& view, const MapExtent& map, ViewportPx viewport, double px, double py,
                double factor) {
    if (!(std::isfinite(factor) && factor > 0.0)) {
        throw std::invalid_argument("zoom_about: factor must be finite and positive");
    }
    const ScaleLimits limits = scale_limits(map, viewport);
    const double old_scale = view.metres_per_pixel;
    const double new_scale =
        std::clamp(old_scale / factor, std::min(limits.min_metres_per_pixel, old_scale),
                   std::max(limits.max_metres_per_pixel, old_scale));

    const WorldPoint anchor = pixel_to_world(view, viewport, px, py);
    // The new centre puts the anchor back under (px, py): its offset from the
    // centre shrinks or grows with the scale.
    const double ratio = new_scale / old_scale;
    view.centre_x = anchor.x + (view.centre_x - anchor.x) * ratio;
    view.centre_y = anchor.y + (view.centre_y - anchor.y) * ratio;
    view.metres_per_pixel = new_scale;
}

}  // namespace lm
