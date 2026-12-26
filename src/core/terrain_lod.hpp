#pragma once

// Which cells the 3D view draws where: the ground is cut into square PATCHES that
// get finer towards the eye, down to one vertex per cell, and whose vertices SLIDE
// from one level to the next, so that patches meet without cracks or jumps. Plain
// math, like core/view3d.hpp, which says what a vertex is given; no GL here.
//
// PATCHES. A patch is patch_quads (P) quads along each side and is named
// (level, x, y). Level L >= 0 has stride 2^L: its vertices are THE MESH of
// core/view3d.hpp with that stride, so level 0 has every cell and level L every
// 2^L-th cell (not an average), and always the last. Along x, vertex index k is at
// cell mesh_vertex_cell(k, nx, 2^L), and the patch has the indices x P to (x + 1) P;
// it starts at cell x P 2^L. The same holds along y, northwards. A patch that starts
// at or past the last cell of an axis has no quads and is never drawn. One that
// reaches past it has its outer vertices on the last cell, so some of its triangles
// are empty. Each quad is cut along its north-west to south-east diagonal.
// Below level 0 the names go on: level L < 0 has 2^-L vertices per cell, vertex k is
// at cell coordinate k 2^L, and the last is again the last cell's centre. What a
// vertex is given there is in detail/ground.hpp.
//
// A NODE (level, x, y) is the 2 x 2 patches of that level from (2x, 2y) on. It
// covers the same cells as patch (level + 1, x, y). The top level is the lowest one
// with a node that covers the whole grid.
//
// RANGES. The LOD DISTANCE of a ground point is
//   d = sqrt((x - eye.x)^2 + (y - eye.y)^2 + h^2),
// with h how far the eye is above or below the range of drawn heights, 0 inside it.
// It needs no height at the point, so two patches agree on it along their shared
// edge, and it is never more than the true distance to the ground there. The range
// of level L is R(L) = rho 2^L dx, with
//   rho = max(lod_min_range_quads, viewport height / (2 tan(fovy / 2) q))
// and q = lod_quad_pixels: at R(L), a quad of level L seen face on is at most q
// pixels.
//
// CHOICE. From the top node down, each of a node's four quarters (patches of its
// level L) is gone into, as a node of level L - 1, if L is above the FLOOR LEVEL and
// some ground of it is nearer than R(L - 1); else it is drawn. So ground drawn at level
// L above the floor is at R(L - 1) or further. The floor is 0 where the cells alone are
// drawn, and below 0 the finest level that is (FRAME, detail/tile_cache.hpp). The
// quarters nearest to the eye come first, so that most hidden ground fails the depth
// test and is not shaded.
//
// HELD BACK. Below level 0 a square can be drawn only once its tile is made
// (detail/tile_cache.hpp), and until then its place is drawn coarser. The caller says
// which squares are in view and which are READY; those from level 0 up always are.
// A square is THERE if it is one of the top node's quarters or a quarter of a square gone
// into, has quads, and is in view. A square S of level L that is there is GONE INTO if
//   1. CHOICE goes into it: L is above the floor and some ground of S is nearer than
//      R(L - 1);
//   2. each quarter of S that has quads and is in view is ready; and
//   3. each of the eight squares of level L around S is there, or has no quads, or is
//      not in view;
// else it is drawn. It is worked out level by level from the top, as 3 asks about squares
// of S's own level. With every square ready this is CHOICE, and with none ready below
// level 0 it is CHOICE with the floor at 0.
// Each patch is given COARSER, a bit for each square of its level around it: set if that
// square has quads, is in view and is not there. Such a square lies in a patch of the next
// level, by 3 at the patch's parent. The bit of the square at (dx, dy), each -1, 0 or 1,
// is (dy + 1) * 3 + dx + 1; bit 4, the patch itself, is never set.
// LOCAL: a square of level K that is not ready changes no patch outside the 3 x 3 squares
// of level K + 1 around its parent S. It keeps S from being gone into; by 3 that holds
// back squares of level K beside S, then of level K - 1 beside those, and so on, which
// reaches less than S's side beyond S.
//
// SLIDING. Take the vertex of a level-L patch with index k on an axis of n cells, at
// cell p. Its PARENT is a vertex of level L + 1: index k / 2, rounded
// down, or rounded up for the last vertex, which gives level L + 1's last one; it is
// at cell q. So an even vertex is its own
// parent, an odd one's is its lower even neighbour, and the last cell never moves.
// (Below level 0 the last index is even, so the parent is simply k / 2.)
// With d the LOD distance at the vertex's cells, both axes,
//   m = clamp((d - a R(L)) / ((b - a) R(L)), 0, 1),  a = slide_start, b = slide_end,
// and 0 at the top level. The vertex is drawn at p + m (q - p) along each axis, and
// every value it carries (ground, drawn level, water depth, slopes, the sediment's and the
// gravel's tint) is mixed in the same proportion from its own at level L and its parent's at level
// L + 1. At m = 0 it is exactly the vertex of level L, at m = 1 exactly its parent:
// three of every four quads have then collapsed, and the fourth is the coarse quad,
// cut along the same diagonal.
// FORCED: a vertex (column, row) of a patch below level 0 that TOUCHES a coarser patch has
// m = 1 at any distance. It does if one of the bits of (ex, 0), (0, ey) and (ex, ey) is set
// in the patch's COARSER, with ex = -1 in column 0, 1 in column P and else 0, and ey the
// same by rows. So only the outermost vertices of a patch are ever forced.
// shaders/terrain.vert repeats SLIDING (patch_vertex, and tile_vertex in detail/tile.hpp
// for the levels below 0).
//
// NO CRACKS. Let D(L) = 2 sqrt(2) P 2^L dx be the diagonal of a level-L node.
// - Two drawn patches that share a point in view differ by at most one level: the parent
//   of the finer one was gone into, so by 3 the squares around the parent are there, and
//   each square around the patch is then there or lies in a patch one level up.
// - From level 0 up 3 holds nothing back, so the patches there are CHOICE's: all ground of
//   a square of level L + 1 that 1 goes into is nearer than R(L) + D(L) <= R(L + 1), and
//   ground beside it that lies in a drawn patch of a level above L + 1 is not.
// - The finer side, of level L, has m = 1 at a shared point. Where nothing is held back,
//   as from level 0 up, the point belongs to a square that is too far to go into, so it is
//   at R(L) or further, which is past b R(L). Below level 0 it is FORCED.
// - The coarser side has m = 0 there. By distance: the finer patch is a quarter of a node
//   that was gone into, so by 1 all its ground is nearer than R(L) + D(L), and that is at
//   most a R(L + 1) if rho >= 2 sqrt(2) P / (2a - 1). Hence lod_min_range_quads. And it is
//   not forced there: a patch two levels above the finer one would touch the same point.
// - Patches of one level give a shared vertex the same m: its distance is the same, and
//   whether it touches a coarser patch is asked of the same squares around it.
// None of this asks for the sign of L. Between level -1 and level 0 the finer side's
// parents are worked out from the cells, as the coarser side's vertices are.
// Where a square beside is not in view nothing is asked: the border with it is not in the
// picture.
// The margins (5 % for m = 1, 3 % for m = 0) are far above the shader's rounding.

#include <cstddef>
#include <functional>
#include <numbers>
#include <vector>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"

namespace lm {

inline constexpr int patch_quads = 32;
static_assert(patch_quads % 2 == 0, "a patch's edges lie on the next level's vertices");
// The size on screen of a quad at the far end of its level's range. The finest that
// keeps the frame rate at 4096 x 4096 (docs/plans/s45b-plan.md).
inline constexpr double lod_quad_pixels = 2.0;
inline constexpr double lod_min_range_quads = 8.0 * patch_quads;
inline constexpr double slide_start = 0.70;  // shares of a level's range
inline constexpr double slide_end = 0.95;
static_assert(lod_min_range_quads * (2.0 * slide_start - 1.0) >=
                      2.0 * std::numbers::sqrt2 * patch_quads &&
                  slide_start < slide_end && slide_end < 1.0,
              "NO CRACKS");

// The vertex shader reads these as three ints.
struct PatchId {
    int level = 0;
    int x = 0;
    int y = 0;

    bool operator==(const PatchId&) const = default;
};

struct PatchIdHash {
    std::size_t operator()(const PatchId& patch) const;
};

// The square of the next level that a patch or square lies in. Not for indices below 0.
PatchId above(PatchId patch);

// The number of vertices of a level along an axis of n >= 1 cells, and the cell
// coordinate of vertex k, held at the last cell's centre (PATCHES). Any level, though
// the vertices must fit an int; at level >= 0 they are mesh_vertices and
// mesh_vertex_cell with stride 2^level.
int level_vertices(int n, int level);
double level_vertex_cell(int k, int n, int level);

// The ground position of a place given in cells: (i, j) is the centre of cell (i, j).
WorldPoint cell_place(const MapExtent& map, vec2 cell);

// nx, ny >= 1, here and below.
int top_level(int nx, int ny);

// What the levels depend on in one frame.
struct LodView {
    WorldPoint eye;
    double height_m = 0.0;  // h
    double range0_m = 0.0;  // R(0)
    int top_level = 0;
    int floor_level = 0;  // at most 0 (CHOICE)
};

// With the floor at level 0. drawn_heights is the range of drawn heights on the map
// (shown_heights). The finer ground can leave it, and d is then a little more than the
// true distance; NO CRACKS does not mind.
LodView lod_view(const OrbitCamera& camera, const MapExtent& map, HeightRange drawn_heights,
                 ViewportPx viewport);

// d, at a ground point, and at the nearest one of a patch that has quads.
double lod_distance(const LodView& view, WorldPoint at);
double patch_distance(const LodView& view, const MapExtent& map, PatchId patch);

// The finest level, from the floor up, whose own mesh, not slid, some of the map can
// have. Where the map's nearest point to the eye is already sliding, that is the next
// level.
int finest_level(const LodView& view, const MapExtent& map);

// The level that CHOICE asks for at a ground point: the finest one L, from the floor up, with
// the point's LOD distance below R(L). A patch drawn there can be finer, for the sake of
// nearer ground in it, but not coarser.
int chosen_level(const LodView& view, WorldPoint at);

// m, for a vertex of this level at this LOD distance.
double slide(const LodView& view, int level, double distance_m);

// Every patch of the frame, in the picture or not. Their quads cover the mesh once.
// With in_view, only those for which it holds. It is also asked about the squares that
// are then split into finer patches, named as patches of their own level, and must hold
// for one if it holds for any patch inside. The patches inside any one square follow each
// other in the list.
std::vector<PatchId> choose_patches(const LodView& view, const MapExtent& map,
                                    const std::function<bool(PatchId)>& in_view = {});

struct ChosenPatch {
    PatchId patch;
    unsigned coarser = 0;  // COARSER (HELD BACK)
};

// COARSER's bit for the square so many steps east and north.
constexpr unsigned coarser_bit(int east, int north) {
    return 1u << ((north + 1) * 3 + east + 1);
}

// choose_patches, held back where a square is not ready (HELD BACK), in the same order.
// in_view is as there. ready is asked only about squares below level 0. An empty test
// holds for every square.
std::vector<ChosenPatch> choose_ready(const LodView& view, const MapExtent& map,
                                      const std::function<bool(PatchId)>& in_view,
                                      const std::function<bool(PatchId)>& ready);

// Whether vertex (column, row) of a patch with these COARSER bits touches a coarser patch
// (FORCED).
bool touches_coarser(unsigned coarser, int column, int row);

// False if the patch is certainly not in the picture: the box of its ground and
// drawn_heights, which must hold every height it is drawn at, is wholly outside one side
// of the view or nearer than the near plane. view_projection takes positions relative to
// anchor (core/view3d.hpp). widening is how many times as wide and as high as the
// picture the view is taken to be.
bool patch_in_view(PatchId patch, const MapExtent& map, HeightRange drawn_heights,
                   const mat4& view_projection, vec3 anchor, double widening = 1.0);

// What the vertex shader gives a vertex of a patch.
struct PatchVertex {
    vec2 cell;                   // where it is drawn, in cells: (i, j) is a cell's centre
    double elevation_m = 0.0;
    double level_m = 0.0;        // drawn level, before exaggeration
    double water_depth_m = 0.0;  // drawn water is where it is > 0: vertex_water_depth, or below
                                 // level 0 THE DRAWN SHORE (detail/ground.hpp), not a true depth
    double slope_x = 0.0;        // true dz/dx, as mesh_normal has it
    double slope_y = 0.0;
    double sand = 0.0;           // share of the sediment tint, 0 to 1
    double gravel = 0.0;         // of the gravel tint, 0 to 1 (THE GRAVEL, detail/ground.hpp)
    double slide = 0.0;          // m
};

// A vertex slid the share `slide` of the way from its own level's values to the next's:
// the only mix of the two in C++, for patch_vertex and tile_vertex (detail/tile.hpp).
PatchVertex slid_vertex(const PatchVertex& own, const PatchVertex& next, double slide);

// Vertex (column, row), both 0 to patch_quads, west to east and south to north, of a
// patch of level 0 or above. water holds the water values (core/view3d.hpp) and sediment
// the thickness in metres, both on z's grid, of which the patch must have at least one
// quad. gravel holds every cell's share of the gravel tint, on the same grid, or is empty for
// none. sea_m is the level of the map's sea (core/view3d.hpp).
PatchVertex patch_vertex(const Field2D<double>& z, const Field2D<double>& water,
                         const Field2D<double>& sediment, const Field2D<double>& gravel,
                         const LodView& view, PatchId patch, int column, int row, double sea_m);

}  // namespace lm
