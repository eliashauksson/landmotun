#pragma once

// The 3D view's plain math: which cells become mesh vertices, how the surface
// is lit, hazed and where it is drawn, and the orbit camera. No GL here, so the
// tests cover it. World coordinates are metres with
// x east, y north and z up, as in core/view2d.hpp and core/math.hpp.

#include "core/field2d.hpp"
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

// THE NORMAL used to light the mesh at cell (i, j): Horn's 3x3 slopes (see
// sim/hillshade.hpp) with the neighbours stride cells away, a neighbour outside
// the grid being clamped to the nearest cell inside it. With w and e the
// clamped western and eastern columns, s and n the southern and northern rows,
// and h(column, row) the elevation:
//   dz/dx = [h(e,n) + 2 h(e,j) + h(e,s) - h(w,n) - 2 h(w,j) - h(w,s)]
//           / (4 (e - w) dx)
// and dz/dy the same way with rows and columns swapped. The distance used is
// the real one between the clamped columns or rows, so at the grid's edge this
// is a one-sided difference and a plane has its exact normal at every cell.
// With stride 1, cells away from the edge get the same slopes as the 2D
// hillshade, which instead halves the slope at the edge. Along an axis with only
// one cell the slope is 0. shaders/terrain.vert repeats the slope rule.
//
// Returns the unit upward normal (-ve dz/dx, -ve dz/dy, 1) / length for the
// surface drawn with heights times exaggeration (ve). z's dx() is the cell
// size. i, j must be inside the grid and stride >= 1. Slopes come from the true
// elevation, including ground below sea level.
vec3 mesh_normal(const Field2D<double>& z, int i, int j, int stride, double exaggeration);

// SEA AND EXAGGERATION. Ground below sea level is drawn lifted to sea level, as
// water. Vertical exaggeration scales the drawn heights; sea level is 0, so it
// stays where it is. Every height given to the camera functions below
// (HeightRange, ground_z_m, target.z) is a drawn height, as these return.
// shaders/terrain.vert repeats shown_height.
inline constexpr double sea_level_m = 0.0;
static_assert(sea_level_m == 0.0, "shown_height scales about height 0");

// The height at which ground of elevation z_m is drawn. exaggeration > 0.
double shown_height(double z_m, double exaggeration);

// HAZE: distant ground fades into the colour of the sky's horizon. The air thins
// with height: at height z its density is exp(-z / H) / L, with
// H = haze_scale_height_m and L = haze_distance_m, so along level ground at sea
// level the share of the ground's own colour that is left falls by 1/e every L
// metres. Integrated along the straight line from the eye to a point, with
// d its length, low the lower of the two heights and x = |height difference| / H:
//   depth = (d / L) * exp(-low / H) * (1 - exp(-x)) / x     (the factor -> 1 as
//   haze  = 1 - exp(-depth)                                   x -> 0)
// Seen from high up, the line is mostly in thin air, so a camera that fits the
// whole map in view shows little haze (about 10 % or less on 10 to 100 km maps),
// while a low view across a large map fades strongly.
//
// Heights and distances are the drawn ones, so with a vertical exaggeration
// other than 1 the haze is that of the stretched scene. shaders/terrain.frag
// repeats haze_amount.
inline constexpr double haze_distance_m = 40000.0;
inline constexpr double haze_scale_height_m = 2000.0;

// The share (0 to 1) of a point's colour replaced by haze, seen over a straight
// line of distance_m between drawn heights height_a_m and height_b_m, in either
// order. Throws std::invalid_argument unless distance_m is finite and not
// negative and both heights are finite.
double haze_amount(double distance_m, double height_a_m, double height_b_m);

// THE ORBIT CAMERA looks at a target point from a distance. azimuth_deg is the
// compass bearing the camera looks ALONG, clockwise from north (as for the
// sun): 0 looks north from south of the target, 90 looks east from the west.
// elevation_deg is how far the camera is above the horizontal through the
// target: near 0 looks along the ground, near 90 straight down.
//
// target.z is meant to be the drawn height at the target (shown_height of the
// ground there). The caller sets it; the camera functions never read the
// elevation field.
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

// A lowest and a highest height, metres. min <= max.
struct HeightRange {
    double min_m = 0.0;
    double max_m = 0.0;
};

// The range of drawn heights on a map whose ground spans elevations.
HeightRange shown_heights(HeightRange elevations, double exaggeration);

// aspect, here and below, is viewport width / height and must be positive and
// finite.

// The middle of the map.
WorldPoint map_centre(const MapExtent& map);

vec3 eye_position(const OrbitCamera& camera);

// The camera's unit axes in world coordinates, exactly those of the view matrix
// (look_at). The sky shader builds each pixel's view ray from them.
struct CameraBasis {
    vec3 forward;  // from the eye to the target
    vec3 right;
    vec3 up;
};

CameraBasis camera_basis(const OrbitCamera& camera);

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
