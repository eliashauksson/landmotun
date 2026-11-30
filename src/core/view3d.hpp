#pragma once

// The 3D view's plain math: which cells become mesh vertices, and the orbit
// camera. No GL here, so the tests cover it. World coordinates are metres with
// x east, y north and z up, as in core/view2d.hpp and core/math.hpp.

#include "core/math.hpp"
#include "core/view2d.hpp"

namespace lm {

// THE MESH has its vertices at cell centres, every stride-th cell along each
// axis: cells 0, s, 2s, ... and always the last cell, n - 1, so the last step
// may be shorter than s. The mesh therefore spans from the first cell centre to
// the last and ends half a cell inside the 2D map's edge. shaders/terrain.vert
// repeats mesh_vertex_cell.

// The mesh has at most about this many vertices per side.
inline constexpr int mesh_target_vertices = 1024;

// The smallest stride that gives max(nx, ny) / stride <= mesh_target_vertices.
// nx, ny >= 1.
int mesh_stride(int nx, int ny);

// The number of vertices along an axis of n >= 1 cells with this stride >= 1.
int mesh_vertices(int n, int stride);

// The cell of vertex k, for k in 0 .. mesh_vertices(n, stride) - 1.
int mesh_vertex_cell(int k, int n, int stride);

// THE ORBIT CAMERA looks at a target point from a distance. azimuth_deg is the
// compass bearing the camera looks ALONG, clockwise from north (as for the
// sun): 0 looks north from south of the target, 90 looks east from the west.
// elevation_deg is how far the camera is above the horizontal through the
// target: near 0 looks along the ground, near 90 straight down.
//
// target.z is meant to be the ground height at the target. The caller sets it;
// nothing here reads the elevation field.
struct OrbitCamera {
    vec3 target;
    double azimuth_deg = 0.0;
    double elevation_deg = 35.0;
    double distance_m = 1.0;  // eye to target, > 0
};

inline constexpr double orbit_fovy_deg = 45.0;  // full vertical field of view
// Short of 0, where the camera would pass under the ground, and of 90, where
// look_at has no up direction.
inline constexpr double orbit_min_elevation_deg = 1.0;
inline constexpr double orbit_max_elevation_deg = 89.0;

// The map's lowest and highest ground, metres. min <= max.
struct HeightRange {
    double min_m = 0.0;
    double max_m = 0.0;
};

// aspect, here and below, is viewport width / height and must be positive and
// finite.

// The middle of the map.
WorldPoint map_centre(const MapExtent& map);

vec3 eye_position(const OrbitCamera& camera);

// The whole map in view: the target at the map's centre, at height ground_z_m,
// looking north from 35 degrees up. The distance is large enough that the box
// around the map stays in view from every azimuth and elevation, so it leaves
// a margin at most angles.
OrbitCamera fit_orbit(const MapExtent& map, HeightRange heights, double ground_z_m,
                      double aspect);

// Distance limits: closest 10 cells (or the fitted distance, if a tiny map
// makes that closer), furthest 4 times the fitted distance.
struct OrbitLimits {
    double min_distance_m = 0.0;
    double max_distance_m = 0.0;
};

OrbitLimits orbit_limits(const MapExtent& map, HeightRange heights, double aspect);

// Zooms by factor (> 1 moves closer). The target stays. A camera already beyond
// a limit (possible after a resize or a new map) does not jump back to it, but
// cannot move further beyond. Throws std::invalid_argument unless factor is
// finite and positive.
void zoom_orbit(OrbitCamera& camera, OrbitLimits limits, double factor);

// Turns the camera for a mouse drag of (dx_px, dy_px) pixels, y up, so that
// the near side of the map follows the mouse. The viewport's width turns the
// azimuth once round (kept in [0, 360)); its height changes the elevation by
// 180 degrees, within the elevation limits.
void orbit_by_pixels(OrbitCamera& camera, ViewportPx viewport, double dx_px, double dy_px);

// Moves the target horizontally for a drag of (dx_px, dy_px) pixels, y up, so
// that the ground follows the mouse: dx along the camera's right, dy along its
// forward direction, both at the size a pixel has at the target's distance.
// (Without a correction for the viewing angle, the ground only keeps up with the
// mouse when seen from above.) The target stays between the first and last cell
// centres. target.z is left as it was.
void pan_orbit(OrbitCamera& camera, const MapExtent& map, ViewportPx viewport, double dx_px,
               double dy_px);

// Near is distance / 1000. Far is just past the furthest corner of the box
// around the map.
struct ClipPlanes {
    double near_m = 0.0;
    double far_m = 0.0;
};

ClipPlanes clip_planes(const OrbitCamera& camera, const MapExtent& map, HeightRange heights);

// ANCHOR: large world coordinates would lose precision in the shader's floats.
// Vertices are therefore given relative to a point near the target, the centre
// of the cell under it, and the large offset goes into the matrix, in double.

// The cell under a point, or the nearest cell for a point outside the map.
CellIndex anchor_cell(const MapExtent& map, WorldPoint point);

// The world position of a cell's centre, at z = 0.
vec3 anchor_position(const MapExtent& map, CellIndex cell);

// Takes positions relative to anchor (world minus anchor) to clip coordinates:
// perspective * look_at * translation(anchor). anchor = {0, 0, 0} takes world
// positions.
mat4 view_projection(const OrbitCamera& camera, double aspect, const MapExtent& map,
                     HeightRange heights, vec3 anchor);

}  // namespace lm
