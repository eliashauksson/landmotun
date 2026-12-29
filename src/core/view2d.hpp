#pragma once

// The 2D map view: which part of the world is on screen. This is the single
// screen <-> world transform. The map shader gets its numbers from here, and so
// must anything else that relates the mouse to the map, so that the picture and
// what is read from it cannot disagree.
//
// Pixels are framebuffer pixels with the origin at the LOWER left corner and y
// pointing up, as in GLSL's gl_FragCoord. Pixel (k, l) covers [k, k+1) x
// [l, l+1), so its centre is (k + 0.5, l + 0.5). Window systems count y
// downwards and may use other units; the caller converts.
//
// World coordinates are metres, x east and y north. Screen right is east and
// screen up is north, with the same metres per pixel along both axes.

#include <optional>

#include "core/field2d.hpp"
#include "core/math.hpp"

namespace lm {

// Where a grid lies in the world, with the meaning of the same names in
// Field2D (core/field2d.hpp).
struct MapExtent {
    int nx = 0;
    int ny = 0;
    double dx = 0.0;  // cell size, metres, > 0
    double origin_x = 0.0;
    double origin_y = 0.0;
};

// Of the grid of z.
MapExtent map_extent(const Field2D<double>& z);

struct ViewportPx {
    int width = 0;  // > 0
    int height = 0;  // > 0

    bool operator==(const ViewportPx&) const = default;
};

// A part of a picture, in pixels from its lower left corner.
struct PixelBox {
    int left = 0;
    int bottom = 0;
    int right = 0;  // one past the last
    int top = 0;

    bool operator==(const PixelBox&) const = default;
};

struct WorldPoint {
    double x = 0.0;
    double y = 0.0;
};

struct CellIndex {
    int i = 0;
    int j = 0;

    bool operator==(const CellIndex&) const = default;
};

// The cell containing a world point, or nothing outside the map.
std::optional<CellIndex> cell_at(const MapExtent& map, WorldPoint point);

// The state is the world point at the middle of the viewport and the scale.
// The viewport is passed to each function rather than stored, so resizing the
// window keeps both.
struct View2D {
    double centre_x = 0.0;  // metres
    double centre_y = 0.0;  // metres
    double metres_per_pixel = 1.0;  // > 0
};

// The whole map, centred, as large as the viewport allows.
View2D fit_view(const MapExtent& map, ViewportPx viewport);

WorldPoint pixel_to_world(const View2D& view, ViewportPx viewport, double px, double py);
vec2 world_to_pixel(const View2D& view, ViewportPx viewport, WorldPoint point);

// Moves the picture by (dx_px, dy_px) pixels, y up, so that the map follows a
// dragging mouse.
void pan_by_pixels(View2D& view, double dx_px, double dy_px);

// Zoom limits. The closest is 256 pixels per cell. The furthest has the map at
// 1/8 of its fitted size. For a map so small that fitting it already needs more
// than 256 pixels per cell, the fitted scale is the closest.
struct ScaleLimits {
    double min_metres_per_pixel = 0.0;
    double max_metres_per_pixel = 0.0;
};

ScaleLimits scale_limits(const MapExtent& map, ViewportPx viewport);

// Zooms by factor (> 1 zooms in, < 1 out) and keeps the world point under
// pixel (px, py) where it is, also when a limit shortens the zoom. A view
// already beyond a limit (possible after a resize) does not jump back to it,
// but cannot move further beyond. Throws std::invalid_argument unless factor is
// finite and positive.
void zoom_about(View2D& view, const MapExtent& map, ViewportPx viewport, double px, double py,
                double factor);

}  // namespace lm
