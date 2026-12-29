#pragma once

// How the 3D view draws rivers: lines over the ground, their width, colour and how much of a
// pixel they cover. The rest of the view's plain math is in core/view3d.hpp, which includes
// this. Its WATER says what water values are.

#include <cstdint>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"

namespace lm {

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

}  // namespace lm
