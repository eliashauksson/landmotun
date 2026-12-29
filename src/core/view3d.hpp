#pragma once

// The 3D view's plain math: which cells become mesh vertices, how the surface
// is lit, hazed and where it is drawn, and the cameras. No GL here, so the
// tests cover it. World coordinates are metres with
// x east, y north and z up, as in core/view2d.hpp and core/math.hpp.

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>

#include "core/colour_scales.hpp"
#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"

namespace lm {

// THE MESH has its vertices at cell centres, every stride-th cell along each
// axis: cells 0, s, 2s, ... and always the last cell, n - 1, so the last step
// may be shorter than s. The mesh therefore spans from the first cell centre to
// the last and ends half a cell inside the 2D map's edge. The stride grows with
// the distance from the eye: the ground is drawn in patches of different levels,
// whose vertices slide from one level's mesh to the next (core/terrain_lod.hpp).
// shaders/terrain.vert repeats mesh_vertex_cell.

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

// The true slopes (dz/dx, dz/dy) that mesh_normal's normal has without exaggeration.
vec2 mesh_slopes(const Field2D<double>& z, int i, int j, int stride);

// WATER. What stands on each cell is told by its WATER VALUE: water_sea on sea,
// the lake depth in metres (above 0) on a lake, and 0 on dry ground
// (sim/depressions.hpp says which is which). The renderers keep these values in
// one texture, so the 2D and 3D views cannot disagree about sea.
inline constexpr double water_sea = -1.0;

// lake_depth_m must be at least 0, and 0 on sea.
double water_value(double lake_depth_m, bool sea);

// SHALLOW LAKES. Where a lake filled, the old lake bed is a flat of sediment, and
// creep and uplift leave pits of millimetres to decimetres in it that the next fill
// finds as lakes and fills again, one step on and one off (S30). Drawn, that
// flickers. On a 32 kyr default map, no cell deeper than 0.5 m changed in 30 steps
// and 0.25 m left 31 cells flipping, so a lake shallower than min_drawn_depth_m is
// drawn as dry ground. Probes and saved fields keep the true fill.
inline constexpr double min_drawn_depth_m = 0.5;

// The water value (above) the renderers draw: a lake shallower than
// min_drawn_depth_m is dry. The 2D and 3D views and the shading check's CPU
// picture all take their water from it.
inline double drawn_water(double lake_depth_m, bool sea) {
    return water_value(lake_depth_m < min_drawn_depth_m ? 0.0 : lake_depth_m, sea);
}

// THE LEVEL OF THE SEA. sea_m, here and below, is the level that the map's sea stands at,
// true metres over 0 as all heights: DepressionFill::sea_level_m (sim/depressions.hpp) of the
// water that is drawn. Where the sea moves (core/sea_level.hpp), it is below 0 most of the time.

// The DRAWN LEVEL of a cell, in true metres: sea_m on sea, the water surface
// z + depth on a lake, and the ground z where it is dry. shaders/terrain.vert
// repeats it.
double drawn_level(double z_m, double water, double sea_m);

// THE SHORELINE. Each mesh vertex carries a WATER DEPTH, which is interpolated
// over its triangles; a fragment is water where the result is above 0. It is
// W - z, with z the vertex's ground and W its water level:
//   on a wet vertex (water value not 0), W is the drawn level;
//   on a dry vertex, W is the lowest of its own z and the drawn levels of the
//   WET ones among the up to 8 mesh vertices around it.
// So a dry vertex never has a depth above 0, and no water appears between dry
// vertices. Towards a wet neighbour, the water reaches as far as the ground lies
// below the water level: on a sea coast, exactly to where the interpolated
// ground is at sea level. Beside two water levels (sea and a lake, or two
// lakes), a dry vertex takes the lower one, and the higher water slopes down
// towards it. With a stride above 1 a dry vertex can lie below a neighbouring
// lake's level; its depth is then 0, and the water reaches right up to it.
//
// Returns that depth for mesh vertex (column, row), both in
// 0 .. mesh_vertices(...) - 1. water holds the water values, on z's grid.
// shaders/terrain.vert repeats the rule.
double vertex_water_depth(const Field2D<double>& z, const Field2D<double>& water, int column,
                          int row, int stride, double sea_m);

// EXAGGERATION. Vertices are drawn at their drawn level times the vertical
// exaggeration. Heights are counted from 0, whatever the sea's level: a sea at
// -60 m is drawn at -120 m with heights twice as steep, and so are the ground and
// the lakes beside it, so nothing shifts against anything else. Every height given to
// the camera functions below (HeightRange, ground_z_m, target.z) is such a
// drawn height, as these return.

// max(z_m, sea_m) times exaggeration (> 0). Given a cell's filled height
// (sim/depressions.hpp), this is the height at which the cell is drawn. Given
// the ground, it is what is drawn where the GPU holds no water values: sea at
// sea level, and no lakes.
double shown_height(double z_m, double exaggeration, double sea_m);

// RIVERS. The 3D view draws each river as a line from cell to receiver
// (sim/flow.hpp), painted on the ground wherever the surface is not water. (The 2D
// map colours whole cells instead.) A cell that has a piece of that line is said to
// have a SEGMENT.
//
// Positions here are in CELL UNITS: the centre of cell (i, j) is (i, j).
//
// THE RIVER LINE runs through the cells' centres with its corners rounded. Each cell c
// with a segment has one PIECE, with r its receiver:
//   from  the middle between the centres of c and r
//   bend  the centre of r
//   to    the middle between the centres of r and its receiver, if r has a segment too
//         (its river_source_bit); else the centre of r (water, or an outlet cell)
//   point(t) = (1 - t)^2 from + 2 t (1 - t) bend + t^2 to,  t in 0 .. 1
// drawn as river_line_parts straight PARTS between point(k / river_line_parts), k = 0,
// 1, ... The piece of c ends where the piece of r starts, in the same direction, and
// the pieces of two cells with one receiver end at one point in one direction: rivers
// join without a corner. Three centres in line give the straight line. A piece stays in
// the triangle of its three points, so within 1.5 cells of c's centre along each axis. A
// river starts half a cell below the centre of its first cell.
//
// LINK BYTE. One byte per cell says where its water goes and whether it can have a
// segment. The low four bits are the direction to the receiver: 0 for a cell
// that is its own receiver, else 1 to 8 for N, NE, E, SE, S, SW, W, NW, in the
// order of FlowDirection (sim/flow.hpp). river_source_bit is set if the cell
// has a segment whenever its drainage area reaches the river threshold: it is
// not its own receiver and not sea, and it is dry, or it is a lake cell whose
// receiver is dry. The last case is a river leaving a lake. Other lake cells
// have no segment, so no lines appear on dry ground along a lake's shore beside
// the water. The piece of a dry cell into the sea or a lake is drawn like any
// other; the water drawn over it hides all but what is on dry ground.
//
// So a cell that is its own receiver is drawn only as the end of its donors'
// pieces: one with enough area but no donor with enough has nothing drawn.
//
// WIDTH LAW: the width of a river of mean discharge Q, core/river_shape.hpp.
//
// PAINT: how much of a pixel the rivers cover, and in which blue. across and up are how
// the position changes from one pixel to the next, to the right and upwards. For one
// piece, take the point of its parts nearest the pixel's centre, the distance d to that
// point and the unit direction u to it (its part's normal if d is 0). Then
// k = hypot(dot(across, u), dot(up, u)) is the cells per pixel along u: for a line this
// makes d / k exactly the distance to it on screen, whatever the viewing angle. With Q
// the discharge of the piece's own cell:
//   size   = log(Q / river_small_discharge_m3_s) /
//            log(river_large_discharge_m3_s / river_small_discharge_m3_s), in 0 .. 1
//   true   = half the law's width, in cells
//   factor = 1 in the accurate look; in the scenic one the square root of the metres per
//            pixel along u over river_true_width_pixel_m, in 1 .. river_scenic_factor
//   k'     = min(k, river_max_cells_per_pixel)
//   line   = in the scenic look k' * (river_small_line_px at size 0 ..
//            river_large_line_px at size 1); 0 in the accurate one (river_line_share)
//   w      = max(min(factor * true, river_max_half_width_cells), line)
// and the piece covers clamp(min((w - d) / k' + 0.5, 2 w / k'), 0, 1): one thinner
// than a pixel covers the share of it that its width is. The pixel's coverage is the
// largest over all pieces. (Not over all parts: in a slanted view the round ends of the
// parts would widen the line all along it, by up to 28 % seen from 10 degrees up.) Its
// shade is the largest coverage * size, divided by the pixel's coverage, so a river over a
// smaller one keeps its colour; 0 is river_small_colour and 1 river_large_colour.
//
// So the accurate look draws a river as wide as the law says, however far: thinner than a
// pixel it only tints it, and from afar most rivers fade out. The scenic look draws it at
// least as a line of 1.5 to 3 pixels, which stands for it from further away and is wider
// for larger rivers. It is also up to 10 times wider from afar (from 100 m a pixel) and the same as the
// accurate one close up (1 m a pixel and less). Between, the factor is a square root so
// that a river still widens on screen as the camera comes closer: in proportion to the
// metres per pixel it would keep one width on screen. Lines have round ends and an edge
// about one pixel wide.
//
// A piece's width and shade are its own cell's, so they step from piece to piece, and
// most where rivers join. No river is drawn wider than 2 * river_max_half_width_cells:
// 360 m on cells of 100 m, which the scenic look reaches at 25 m^3/s, and 36 m on cells of
// 10 m. The width of the largest line at the cap is the same, so both need the same
// search.
//
// Up to river_max_cells_per_pixel a line keeps its width on screen. Beyond that the shape
// stays as it is there, in cells: on screen it narrows as 1 / k, so distant rivers get
// thinner and fainter instead of covering more and more of the land. Under a pixel wide,
// they can break up and shimmer. A piece's coverage ends at most river_max_reach_cells
// from it, which bounds the search and lets a piece be skipped whose three points' box is
// further from the pixel. shaders/terrain.frag repeats the rule; the renderer
// passes it the constants below.
//
// NEARBY. The shader alone first asks whether a river can be near at all, as most of the
// land has none: the cells are grouped in blocks of river_block_cells along each side,
// from cell (0, 0) on, and each block has the largest drainage area of a cell with the
// source bit in it or in the eight blocks around it, 0 without one. A cell that can cover
// a pixel lies at most 1.5 + river_max_reach_cells from its centre along each axis, and
// at most half a cell more from the cell the centre is in. That is less than a block's
// side and one cell, so it is in that cell's block or beside it. Where the block's area is below
// the threshold the pixel has no river, and nothing is searched; the picture is the same.
inline constexpr std::uint8_t river_source_bit = 16;
inline constexpr std::uint8_t river_direction_mask = 15;
inline constexpr int river_line_parts = 4;
inline constexpr double river_small_discharge_m3_s = 0.03;
inline constexpr double river_large_discharge_m3_s = 1000.0;
inline constexpr double river_scenic_factor = 10.0;
inline constexpr double river_true_width_pixel_m = 1.0;
// Half-widths, pixels.
inline constexpr double river_small_line_px = 0.75;
inline constexpr double river_large_line_px = 1.5;
inline constexpr double river_max_cells_per_pixel = 1.2;
inline constexpr double river_max_half_width_cells =
    river_large_line_px * river_max_cells_per_pixel;
inline constexpr double river_max_reach_cells =
    river_max_half_width_cells + 0.5 * river_max_cells_per_pixel;
inline constexpr int river_block_cells = 4;
static_assert(0.5 + 1.5 + river_max_reach_cells < river_block_cells + 1.0, "NEARBY");

// How wide rivers are drawn in 3D. It changes the picture, never the world.
enum class Look { accurate, scenic };

constexpr const char* look_name(Look look) {
    return look == Look::scenic ? "scenic" : "accurate";
}

// The most the law's width is multiplied by in a look: factor above.
constexpr double river_widest_factor(Look look) {
    return look == Look::scenic ? river_scenic_factor : 1.0;
}

// 1 where a river thinner than its line is drawn as that line, 0 where it is drawn at its
// true width however thin: drawn above.
constexpr double river_line_share(Look look) {
    return look == Look::scenic ? 1.0 : 0.0;
}

// The link byte of a cell whose receiver is (di, dj) cells away, each -1, 0 or
// 1, else std::invalid_argument. water and receiver_water are the water values
// of the cell and of its receiver.
std::uint8_t river_link_byte(int di, int dj, double water, double receiver_water);

// A piece of THE RIVER LINE, in cells.
struct RiverPiece {
    vec2 from;
    vec2 bend;
    vec2 to;
};

// The piece of a cell whose link byte has the source bit. receiver_link is its
// receiver's link byte.
RiverPiece river_piece(CellIndex cell, std::uint8_t link, std::uint8_t receiver_link);

// point(t) above, t in 0 .. 1.
vec2 river_piece_point(const RiverPiece& piece, double t);

// The place of a discharge (not negative) on the scale of the line widths and colours,
// 0 to 1: size above.
double river_size(double discharge_m3_s);

// true and line / k' above, for a discharge (not negative): half the law's width in
// cells of dx_m, and half the least width in pixels.
double river_true_half_width_cells(double discharge_m3_s, double dx_m);
double river_line_half_width_px(double discharge_m3_s);

// What gave a piece its width: the line, the law, the law times a factor above 1, or
// the widest there is.
enum class RiverWidthRule { line, law, widened, cap };

struct RiverPaint {
    double coverage = 0.0;  // 0 to 1
    double shade = 0.0;     // 0 to 1; 0 without coverage
    // Of the piece that covers the pixel most. For tests.
    RiverWidthRule rule = RiverWidthRule::line;
};

// A map's rivers and how they are drawn. The fields are on one grid.
struct Rivers {
    const Field2D<std::uint8_t>& links;  // link bytes
    const Field2D<double>& area_m2;      // drainage areas
    double threshold_m2;                 // the least area of a river
    double discharge_per_m2;             // m^3/s per m^2 of drainage area
    Look look;
};

// The paint of a pixel centred at `at`. at, across and up must be finite. Throws
// std::invalid_argument for grids of different sizes.
RiverPaint river_paint(const Rivers& rivers, vec2 at, vec2 across, vec2 up);

// Each block's area (NEARBY), as the floats that the shader compares; block (0, 0) holds
// cell (0, 0), and the last ones can be narrower. Throws std::invalid_argument for grids
// of different sizes.
Field2D<float> nearby_river_areas(const Field2D<std::uint8_t>& links,
                                  const Field2D<double>& area_m2);

// LOOK of the 3D surface (shaders/terrain.frag, which the renderer passes these).
// Colours are RGB, each in [0, 1].
// The light on ground facing away from the sun, as a share of the most.
inline constexpr double terrain_ambient = 0.25;
// The sky at the horizon, which is also the colour of the haze.
inline constexpr std::array<double, 3> sky_horizon_colour = {0.72, 0.80, 0.88};
// Sea and lakes.
inline constexpr std::array<double, 3> terrain_water_colour = {0.17, 0.36, 0.55};
// The smallest and the largest rivers (PAINT). Equal to the ends of the 2D map's rivers
// (shaders/map.frag) by choice, and not tied to them.
inline constexpr std::array<double, 3> river_small_colour = {0.30, 0.62, 0.95};
inline constexpr std::array<double, 3> river_large_colour = {0.02, 0.10, 0.55};
// Bare rock fades in between these slope angles, given as their cosines.
inline constexpr double rock_starts_cos = 0.8660254;  // 30 degrees
inline constexpr double all_rock_cos = 0.7071068;     // 45 degrees
// SEDIMENT TINT. Land turns from its own colour to sand as the sediment on it
// goes from nothing to sand_full_m. Each mesh vertex takes its cell's share,
// min(thickness / sand_full_m, 1), and the shares are interpolated. sand_full_m
// is only the look: it equals the erosion's full_cover_m (sim/erosion.hpp) by
// choice and is not tied to it.
inline constexpr std::array<double, 3> sand_colour = {0.87, 0.74, 0.52};
inline constexpr double sand_full_m = 1.0;
inline double sand_share(double sediment_m) {
    return std::clamp(sediment_m / sand_full_m, 0.0, 1.0);
}
// GRAVEL TINT. Over the sediment's, dry land turns to this pale grey by each mesh vertex's share of
// gravel, which THE GRAVEL in detail/ground.hpp defines for the tiles and for the cells.
inline constexpr std::array<double, 3> gravel_colour = {0.80, 0.78, 0.74};

// THE GROUND'S COLOUR. Where the ground is coloured by something other than its height
// (GroundColour, core/colour_scales.hpp), dry land takes the scale's colour in place of the
// height's colour and of the tints of bare rock, sand and gravel, and only ground_light_share
// of the light's shades. Water, haze and the light on rivers stay. The value from 0 to 1 at a
// point comes from the scale's values of the four cells around it, those outside the map
// being the nearest inside:
//   uplift, sediment  interpolated between the cells' centres (sediment after its logarithm)
//   hardness          1 or 0 of the cells interpolated the same way and cut at one half
//                     (hard_share), so that hard rock has a sharp edge and there are two
//                     colours: the scale's last by that share, over its first
//   area              the nearest cell's own, since a river's area beside a slope's has
//                     nothing between. Where that cell is sea the ground stays natural: the
//                     shoreline follows the heights and not the cells, so a strip of land can
//                     lie in a sea cell, whose area is a river mouth's
// Rivers over it: THE RIVER'S COLOUR (core/colour_scales.hpp) by the value at the point, and
// none over the area, whose scale has them at its top. shaders/terrain.frag repeats all this.

// The value at a point from the scale's values of the cells south-west, south-east,
// north-west and north-east of it; within is its place between their centres, 0 to 1 each.
// For hardness not yet cut.
double ground_value(GroundColour colour, const std::array<double, 4>& corners, vec2 within);

// Hard rock's share of a pixel: the value cut at one half, with an edge one pixel wide.
// change is how much the value changes over the pixel (value_change).
double hard_share(double value, double change);

// |d/dx| + |d/dy| of the interpolated value on screen: its slope at the point in the cell
// times the pixel's steps across and up, in cells. Not the difference of two pixels' values:
// from afar the value can rise and fall again between them.
double value_change(const std::array<double, 4>& corners, vec2 within, vec2 across, vec2 up);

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
// other than 1 the haze is that of the stretched scene. The heights are counted
// from the drawn sea: the caller takes sea_m times the exaggeration off both, so a
// view over the sea has the same haze at every level. shaders/haze.glsl
// repeats haze_amount.
inline constexpr double haze_distance_m = 40000.0;
inline constexpr double haze_scale_height_m = 2000.0;

// The share (0 to 1) of a point's colour replaced by haze, seen over a straight
// line of distance_m between height_a_m and height_b_m, drawn heights over the drawn
// sea, in either order. Throws std::invalid_argument unless distance_m is finite and not
// negative and both heights are finite.
double haze_amount(double distance_m, double height_a_m, double height_b_m);

// THE ORBIT CAMERA looks at a target point from a distance. azimuth_deg is the
// compass bearing the camera looks ALONG, clockwise from north (as for the
// sun): 0 looks north from south of the target, 90 looks east from the west.
// elevation_deg is how far the camera is above the horizontal through the
// target: near 0 looks along the ground, near 90 straight down.
//
// target.z is a drawn height (shown_height), meant to be at or near the ground
// at the target. The caller sets it; the camera functions never read the
// elevation field.
struct OrbitCamera {
    vec3 target;
    double azimuth_deg = 0.0;
    double elevation_deg = 35.0;
    double distance_m = 1.0;  // eye to target, > 0

    bool operator==(const OrbitCamera&) const = default;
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

// The lowest and the highest value of a field that is not empty.
HeightRange height_range(const Field2D<double>& z);

// The range of drawn heights on a map whose ground spans elevations.
HeightRange shown_heights(HeightRange elevations, double exaggeration, double sea_m);

// aspect, here and below, is viewport width / height and must be positive and
// finite.

// THE CUT: the 3D view leaves out the outermost hidden_edge_m of ground on each side.
// Dry cells of an outlet edge never rise (RISE, sim/uplift.hpp), so rising land beside
// them ends in a steep wall down to the edge, which no real land has. Where the edge
// sinks, the land beside it sinks too and has no such wall; the cut is the same. The cells are
// simulated, probed, saved and drawn in 2D as before. At most 1/32 of the shorter side
// is left out, so small maps keep their ground. shaders/terrain.vert clips there.
inline constexpr double hidden_edge_m = 1000.0;

// The part of the map that is drawn in 3D: from the first of its cells' centres to the
// last along each axis.
MapExtent shown_extent(const MapExtent& map);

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

// The axes of a view with a level horizon: a compass heading, clockwise from north, and a pitch
// above the horizontal, within -90 .. 90. They come from the angles, so it also looks straight up
// and down.
CameraBasis level_axes(double heading_deg, double pitch_deg);

// THE FREE CAMERA stands anywhere and looks anywhere, with any roll: a place and three axes, which
// are unit vectors at right angles to one another, with cross(right, forward) = up.
struct FreeCamera {
    vec3 eye;  // z is a drawn height
    CameraBasis axes = level_axes(0.0, 0.0);
};

// THE EYE: all that drawing needs of a camera: the renderer, the choice of patches and the
// tiles. Made from any camera, implicitly on purpose, so that a camera is given where an eye
// is asked for.
struct EyeView {
    EyeView(const OrbitCamera& camera);
    EyeView(const FreeCamera& camera);

    vec3 position;
    CameraBasis basis;
    double near_m;
    WorldPoint anchor_at;  // its cell is the ANCHOR: the orbit's target, the free eye itself
};

// The pixels that a ball can cover, and up to a few more; those of the whole picture if it
// reaches to the eye, and none if it lies outside. centre is as drawn.
PixelBox shown_box(const EyeView& eye, ViewportPx viewport, vec3 centre, double radius_m);

// The whole map in view: the target at the map's centre, at height ground_z_m,
// looking north from 35 degrees up. The distance is large enough that the box
// around the map stays in view from every azimuth and elevation, so it leaves
// a margin at most angles.
OrbitCamera fit_orbit(const MapExtent& map, HeightRange heights, double ground_z_m,
                      double aspect);

// Distance limits: closest closest_distance_m, or 2 cells or the fitted distance where
// that is less (small cells, a tiny map); furthest 4 times the fitted distance.
inline constexpr double closest_distance_m = 50.0;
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

// The direction from the eye through a place on the screen, in pixels from the lower left
// corner (y up), a unit vector.
vec3 pixel_ray(const OrbitCamera& camera, ViewportPx viewport, double px, double py);

// Where on the screen a world point is drawn; nothing for one that is not in front of the eye.
std::optional<vec2> pixel_of(const OrbitCamera& camera, ViewportPx viewport, vec3 point);

// The drawn height at a place.
using DrawnGround = std::function<double(WorldPoint)>;

// THE PICK: the first point where the ray from the eye goes from above the drawn ground to on
// or below it, inside map (the app gives shown_extent, less the half cell at its edge that 3D
// does not draw). ground must lie within heights (the app: map_level_bound, detail/tile.hpp,
// times the exaggeration). A step is 1 % of the distance from the eye, at least 1 m and at
// most half a cell, and the last one is halved until it is below 1 cm. So a ray that only
// grazes a crest can pass it and end on the ground behind. Nothing if the ray leaves the map
// or heights first, or if the eye is on or under the ground.
std::optional<vec3> pick_ground(const OrbitCamera& camera, ViewportPx viewport, double px,
                                double py, const MapExtent& map, HeightRange heights,
                                const DrawnGround& ground);

// Whether ground stands between a point on it and the eye, by a march in steps of half a cell
// until the line leaves map or is above highest_m. The first cell and a half of the line is not
// asked: where ground is that of the cells, the point can lie below it, as in a river's bed that
// only the made-up ground has.
bool behind_ground(const OrbitCamera& camera, vec3 point, const MapExtent& map,
                   double highest_m, const DrawnGround& ground);

// Slides the target along the line of sight to this depth from the eye. The eye and the
// direction stay, so the picture does too. Throws std::invalid_argument unless depth_m is
// finite and above 0.
void set_target_depth(OrbitCamera& camera, double depth_m);

// The deepest target that lifts the eye no further (eye_lift, whose clearance grows with the
// target's distance), or its present depth if that is deeper.
double deepest_target(const OrbitCamera& camera, double ground_under_eye_m);

// THE ZOOM about a spot in front of the eye, as zoom_about does in 2D. The limits hold for the
// distance to the target, which can be much nearer than the spot, so the target first slides to
// the spot's depth, but no nearer than now and no deeper than deepest_m. Then the eye and the
// target move on straight lines to the spot by the same factor, within limits as in zoom_orbit:
// no direction changes, so the spot stays at its pixel. The target's height moves too. Throws
// std::invalid_argument unless factor is finite and positive.
void zoom_orbit_about(OrbitCamera& camera, OrbitLimits limits, double factor, vec3 spot,
                      double deepest_m);

// The same compass bearing within [0, 360).
double wrapped_azimuth(double azimuth_deg);

// Turns the camera for a mouse drag of (dx_px, dy_px) pixels, y up, so that
// the near side of the map follows the mouse. The viewport's width turns the
// azimuth once round (wrapped_azimuth); its height changes the elevation by
// 180 degrees, within the elevation limits.
void orbit_by_pixels(OrbitCamera& camera, ViewportPx viewport, double dx_px, double dy_px);

// The eye stays this far above the ground as drawn under it, in drawn metres, and at
// least this many times the near plane's distance: else the near plane would cut the
// ground away at the bottom of the picture. From 4 times, ground that rises 3 m a metre
// is still whole.
inline constexpr double eye_clearance_m = 2.0;
inline constexpr double eye_clearance_of_near = 4.0;
// So this is how near the free camera's near plane is.
inline constexpr double free_near_m = eye_clearance_m / eye_clearance_of_near;

// How far the whole camera must rise for that: 0 if it is clear already. An orbit's target is
// at or near the ground, but the eye can stand behind a ridge, or in it.
double eye_lift(const EyeView& eye, double ground_under_eye_m);

// The size on the ground, seen face on at this distance from the eye, of a pixel.
double orbit_metres_per_pixel(double distance_m, ViewportPx viewport);

// Moves the target horizontally for a drag of (dx_px, dy_px) pixels, y up, so
// that the ground follows the mouse: dx along the camera's right, dy along its
// forward direction, both at the size a pixel has at the target's distance.
// (Without a correction for the viewing angle, the ground only keeps up with the
// mouse when seen from above.) The target stays between the first and last cell
// centres of map (the app gives shown_extent); one that a zoom has left beside them
// moves no further out. target.z is left as it was.
void pan_orbit(OrbitCamera& camera, const MapExtent& map, ViewportPx viewport, double dx_px,
               double dy_px);

// THE SWITCH between the 2D and the 3D view keeps the place and the size of a pixel on the
// ground: view.metres_per_pixel = orbit_metres_per_pixel(camera.distance_m, viewport). No
// zoom limit is applied, so going there and back changes nothing: zoom_about and zoom_orbit
// leave a view beyond their limits where it is.
View2D flat_from_orbit(const OrbitCamera& camera, ViewportPx viewport);

// camera with its target at the view's centre, or at the nearest point between the first and
// last cell centres of map (the app gives shown_extent; as in pan_orbit, a target beside them
// may stay there), and the distance above. Its angles and target.z stay.
OrbitCamera orbit_from_flat(OrbitCamera camera, const View2D& view, const MapExtent& map,
                            ViewportPx viewport);

// Where north points on screen for a camera with this azimuth: a unit vector, x right and
// y up.
vec2 north_on_screen(double azimuth_deg);

// The distance of the near plane: camera.distance_m / 1000. There is no far plane
// (perspective_reversed, core/math.hpp).
double near_distance(const OrbitCamera& camera);

// ANCHOR: large world coordinates would lose precision in the shader's floats.
// Vertices are therefore given relative to a point near the target, or near the
// free camera's eye, the centre of the cell under it, and the large offset goes into the
// matrix, in double.

// The cell under a point, or the nearest cell for a point outside the map.
CellIndex anchor_cell(const MapExtent& map, WorldPoint point);

// The world position of a cell's centre, at z = 0.
vec3 anchor_position(const MapExtent& map, CellIndex cell);

// Takes positions relative to anchor (world minus anchor) to clip coordinates:
// perspective_reversed * view_from_axes * translation(anchor). anchor = {0, 0, 0} takes world
// positions.
mat4 view_projection(const EyeView& eye, double aspect, vec3 anchor);

}  // namespace lm
