#include "detail/tile.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "core/parallel.hpp"

namespace lm {
namespace {

// The vertex indices of a patch along one axis.
struct Indices {
    int first;
    int last;   // of the patch, held at the map's
    int end;    // the map's last

    int at(int column) const { return std::min(first + column, last); }
};

// Checks the patch, for an axis of n cells.
Indices indices_of(int index, int n, int level) {
    if (level >= 0 || level < detail_deepest_level) {
        throw std::invalid_argument("tile: the level must be -14 to -1");
    }
    const int end = level_vertices(n, level) - 1;
    const std::int64_t first = std::int64_t{index} * patch_quads;
    if (first < 0 || first >= end) {
        throw std::invalid_argument("tile: the patch has no quads on the map");
    }
    return {static_cast<int>(first),
            static_cast<int>(std::min<std::int64_t>(first + patch_quads, end)), end};
}

void include(HeightRange& range, double level_m) {
    range.min_m = std::min(range.min_m, level_m);
    range.max_m = std::max(range.max_m, level_m);
}

// How far curved pieces of these heights, with the octaves of a level, can go beyond them.
double level_margin_m(HeightRange heights, double dx_m, int level) {
    constexpr double rounding_m = 1e-6;  // far above what adding up the surface loses
    double margin = curved_widening * (heights.max_m - heights.min_m) + rounding_m;
    for (int octave_level = -2; octave_level >= level; --octave_level) {
        margin += detail_octave_bound(dx_m, octave_level);
    }
    return margin;
}

constexpr HeightRange no_heights{.min_m = std::numeric_limits<double>::infinity(),
                                 .max_m = -std::numeric_limits<double>::infinity()};

// The bound of a level made from cells of these heights and second heights, near water of
// these drawn levels: the free ground is between the curved pieces of the two heights (DEEP
// WATER), and held ground and water are between it and those levels, a cap
// shore_least_depth_m below them. Each of the two has its own margin: over open sea both
// ranges are narrow, though the bed is far below the second heights.
HeightRange surface_bound(HeightRange heights, HeightRange second, HeightRange water,
                          double dx_m, int level) {
    const double margin = level_margin_m(heights, dx_m, level);
    const double second_margin = level_margin_m(second, dx_m, level);
    return {.min_m = std::min({heights.min_m - margin, second.min_m - second_margin,
                               water.min_m - shore_least_depth_m}),
            .max_m = std::max({heights.max_m + margin, second.max_m + second_margin,
                               water.max_m})};
}

}  // namespace

Tile make_tile(const DetailSource& source, PatchId patch) {
    const Field2D<double>& cells = *source.ground;
    const int level = patch.level;
    const Indices along_x = indices_of(patch.x, cells.nx(), level);
    const Indices along_y = indices_of(patch.y, cells.ny(), level);
    const double spacing = std::ldexp(1.0, level);  // in cells, exact

    // The vertices of level K that the slopes of OWN and NEXT read: two more on each
    // side, but at the map's edge, where mesh_normal then holds the last one.
    const CellIndex first{std::max(along_x.first - 2, 0), std::max(along_y.first - 2, 0)};
    const CellIndex last{std::min(along_x.last + 2, along_x.end),
                         std::min(along_y.last + 2, along_y.end)};
    const auto place = [&](int kx, int ky) { return vec2{kx * spacing, ky * spacing}; };
    const DetailGround surface(source, level, place(first.i, first.j), place(last.i, last.j));
    std::vector<GroundPoint> points;
    Field2D<double> ground(last.i - first.i + 1, last.j - first.j + 1, cells.dx() * spacing);
    points.reserve(ground.size());
    for (int row = 0; row < ground.ny(); ++row) {
        for (int column = 0; column < ground.nx(); ++column) {
            const vec2 at = place(first.i + column, first.j + row);
            points.push_back(surface.at(at.x, at.y));
            ground(column, row) = points.back().ground_m;
        }
    }

    Tile tile{.patch = patch, .vertices = {}, .levels = no_heights};
    tile.vertices.reserve(std::size_t{patch_quads + 1} * std::size_t{patch_quads + 1});
    for (int row = 0; row <= patch_quads; ++row) {
        for (int column = 0; column <= patch_quads; ++column) {
            const int kx = along_x.at(column);
            const int ky = along_y.at(row);
            const GroundPoint& point = points[ground.index(kx - first.i, ky - first.j)];
            // The slopes from the vertices `stride` away.
            const auto values = [&](int stride) {
                const vec2 slopes = mesh_slopes(ground, kx - first.i, ky - first.j, stride);
                return TileValues{.ground_m = point.ground_m,
                                  .level_m = point.level_m,
                                  .water_depth_m = point.water_depth_m,
                                  .sand = point.sand,
                                  .slope_x = slopes.x,
                                  .slope_y = slopes.y};
            };
            TileVertex vertex{.own = values(1), .next = {}};
            include(tile.levels, vertex.own.level_m);
            if (kx % 2 == 0 && ky % 2 == 0) {
                if (level < -1) {
                    // LEVELS: the surface is that of level K + 1 already, here and at
                    // the vertices two away.
                    vertex.next = values(2);
                } else {
                    // A cell's centre, where its mesh is the cell's own values.
                    const vec2 at = place(kx, ky);
                    const GroundPoint cell = surface.cells_mesh(at.x, at.y);
                    const vec2 slopes = surface.cells_slopes(at.x, at.y);
                    vertex.next = {cell.ground_m, cell.level_m, cell.water_depth_m,
                                   cell.sand,     slopes.x,     slopes.y};
                }
                include(tile.levels, vertex.next.level_m);
            }
            tile.vertices.push_back(vertex);
        }
    }
    return tile;
}

PatchVertex tile_vertex(const Tile& tile, const LodView& view, const MapExtent& map,
                        unsigned coarser, int column, int row) {
    const int level = tile.patch.level;
    const Indices along_x = indices_of(tile.patch.x, map.nx, level);
    const Indices along_y = indices_of(tile.patch.y, map.ny, level);
    const CellIndex index{along_x.at(column), along_y.at(row)};
    const auto vertex = [&](CellIndex k) -> const TileVertex& {
        return tile.vertices[static_cast<std::size_t>(k.j - along_y.first) *
                                 static_cast<std::size_t>(patch_quads + 1) +
                             static_cast<std::size_t>(k.i - along_x.first)];
    };
    const auto cell = [&](CellIndex k) {
        return vec2{level_vertex_cell(k.i, map.nx, level), level_vertex_cell(k.j, map.ny, level)};
    };
    // Where the parent is on this level: the last index is even, so it is its own.
    const CellIndex parent{index.i - index.i % 2, index.j - index.j % 2};
    const vec2 at = cell(index);
    const vec2 to = cell(parent);
    const double m = touches_coarser(coarser, column, row)
                         ? 1.0
                         : slide(view, level, lod_distance(view, cell_place(map, at)));
    const auto drawn = [](vec2 place, const TileValues& values) {
        return PatchVertex{.cell = place,
                           .elevation_m = values.ground_m,
                           .level_m = values.level_m,
                           .water_depth_m = values.water_depth_m,
                           .slope_x = values.slope_x,
                           .slope_y = values.slope_y,
                           .sand = values.sand};
    };
    return slid_vertex(drawn(at, vertex(index).own), drawn(to, vertex(parent).next), m);
}

std::vector<Tile> make_tiles(const DetailSource& source, std::span<const PatchId> patches) {
    std::vector<Tile> tiles(patches.size());
    parallel_for(patches.size(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            tiles[k] = make_tile(source, patches[k]);
        }
    });
    return tiles;
}

HeightRange tile_level_bound(const DetailSource& source, PatchId patch) {
    const Field2D<double>& ground = *source.ground;
    const Indices along_x = indices_of(patch.x, ground.nx(), patch.level);
    const Indices along_y = indices_of(patch.y, ground.ny(), patch.level);
    const double spacing = std::ldexp(1.0, patch.level);
    const auto from = [&](int k) {
        return std::max(static_cast<int>(std::floor(k * spacing)) - 2, 0);
    };
    const auto to = [&](int k, int n) {
        return std::min(static_cast<int>(std::ceil(k * spacing)) + 2, n - 1);
    };
    // The free ground is within the margin of the cells that a curved piece reads, up to two
    // away, and the levels L of the squares' corners come from the wet cells beside those.
    HeightRange heights = no_heights;
    HeightRange second = no_heights;
    HeightRange levels = no_heights;
    for (int j = from(along_y.first); j <= to(along_y.last, ground.ny()); ++j) {
        for (int i = from(along_x.first); i <= to(along_x.last, ground.nx()); ++i) {
            const std::size_t k = ground.index(i, j);
            const double z = ground.values()[k];
            include(heights, z);
            const double water =
                drawn_water(source.lake_depth->values()[k], source.sea->values()[k] != 0);
            include(second, second_height(z, water, ground.dx()));
            if (water != 0.0) {
                include(levels, drawn_level(z, water));
            }
        }
    }
    return surface_bound(heights, second, levels, ground.dx(), patch.level);
}

HeightRange map_level_bound(HeightRange elevations, double dx_m, int level) {
    // A lake's surface is between the lowest and the highest ground, and the sea's is at
    // sea level. A second height is between a cell's own and its water's level.
    HeightRange levels = elevations;
    include(levels, sea_level_m);
    return surface_bound(elevations, levels, levels, dx_m, level);
}

}  // namespace lm
