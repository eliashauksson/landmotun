#pragma once

// Tiles: the vertices of one patch below level 0 (PATCHES, core/terrain_lod.hpp) with
// the surface of detail/ground.hpp on them, ready to be drawn.
//
// VERTICES. Vertex (column, row), 0 to patch_quads each, of patch (K, x, y) has the
// index x patch_quads + column along x, held at the level's last vertex, and the same
// along y. Past the map's edge a tile therefore repeats the last vertex.
//
// OWN is the surface of level K there (detail_point), and the slopes by mesh_normal's
// rule on the ground of level K's own vertices, under water too: their spacing in place
// of a cell, and the last vertex held at the map's edge.
//
// NEXT is OWN of level K + 1, at the vertices that level has too: those with both
// indices even. Elsewhere it is zeros. Above level -1 comes level 0, which shows the
// cells: ground z, drawn_level, vertex_water_depth, sand, gravel and mesh_normal's slopes, as
// patch_vertex gives them. A vertex that slides is drawn between the two (tile_vertex).

#include <span>
#include <vector>

#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"

namespace lm {

struct TileValues {
    double ground_m = 0.0;
    double level_m = 0.0;
    double water_depth_m = 0.0;  // its sign says where water is drawn (THE DRAWN SHORE)
    double sand = 0.0;
    double gravel = 0.0;
    double slope_x = 0.0;  // true dz/dx
    double slope_y = 0.0;
};

struct TileVertex {
    TileValues own;
    TileValues next;
};

struct Tile {
    PatchId patch;
    std::vector<TileVertex> vertices;  // (patch_quads + 1)^2, row by row from the south-west
    HeightRange levels;                // of the drawn levels, own and next, true metres
};

// Throws std::invalid_argument for a level outside detail_deepest_level to -1, or a
// patch without a quad on the map.
Tile make_tile(const DetailSource& source, PatchId patch);

// What the vertex shader gives vertex (column, row) of the tile's patch, as patch_vertex
// does for the levels from 0 up (SLIDING, core/terrain_lod.hpp): OWN there, mixed with
// the parent's NEXT, and that alone where the vertex touches a coarser patch (FORCED).
// map is the grid of the cells, and coarser the patch's bits (HELD BACK).
PatchVertex tile_vertex(const Tile& tile, const LodView& view, const MapExtent& map,
                        unsigned coarser, int column, int row);

// The tiles in the order of the patches, shared between threads.
std::vector<Tile> make_tiles(const DetailSource& source, std::span<const PatchId> patches);

// A range that holds make_tile's levels, found from the cells alone, which is much
// faster. Throws as make_tile.
HeightRange tile_level_bound(const DetailSource& source, PatchId patch);

// Its two steps: the range for a source without channels, and that range widened to hold what
// the channels bring the ground to. Beside rivers the second takes over ten times as long.
HeightRange level_bound_without_channels(const DetailSource& source, PatchId patch);
HeightRange with_channels(HeightRange bound, const DetailSource& source, PatchId patch);

// A range that holds that bound for every patch of this level or a coarser one, on a map
// of cells dx_m wide whose ground spans elevations and whose sea stands at sea_m.
HeightRange map_level_bound(HeightRange elevations, double dx_m, int level, double sea_m);

}  // namespace lm
