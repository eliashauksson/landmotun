#include "detail/tile.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "core/parallel.hpp"
#include "core/river_shape.hpp"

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

constexpr HeightRange no_heights{.min_m = std::numeric_limits<double>::infinity(),
                                 .max_m = -std::numeric_limits<double>::infinity()};

// Where ground between these heights can be with the octaves of a level on it.
HeightRange with_octaves(HeightRange heights, double dx_m, int level) {
    // Far above what adding up the surface loses, which grows as round_least gets smaller.
    constexpr double rounding_m = 1e-4;
    double margin = rounding_m;
    for (int octave_level = -2; octave_level >= level; --octave_level) {
        margin += detail_octave_bound(dx_m, octave_level);
    }
    return {.min_m = heights.min_m - margin, .max_m = heights.max_m + margin};
}

// The bound of a level whose free ground is in this range, near water of these drawn levels:
// held ground and water are between the two, a cap shore_least_depth_m below the levels.
HeightRange surface_bound(HeightRange free_ground, HeightRange water) {
    return {.min_m = std::min(free_ground.min_m, water.min_m - shore_least_depth_m),
            .max_m = std::max(free_ground.max_m, water.max_m)};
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
                                  .gravel = point.gravel,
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
                                   cell.sand,     cell.gravel,  slopes.x,
                                   slopes.y};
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
                           .sand = values.sand,
                           .gravel = values.gravel};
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

HeightRange level_bound_without_channels(const DetailSource& source, PatchId patch) {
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
    // The free ground is within the margin of the 4 x 4 cells around a point, and the levels L of
    // the squares' corners come from the wet cells beside those.
    HeightRange heights = no_heights;
    HeightRange second = no_heights;
    HeightRange levels = no_heights;
    for (int j = from(along_y.first); j <= to(along_y.last, ground.ny()); ++j) {
        for (int i = from(along_x.first); i <= to(along_x.last, ground.nx()); ++i) {
            const SourceCell cell = source_cell(source, ground.index(i, j));
            include(heights, cell.ground_m);
            include(second, cell.second_m);
            if (cell.water != 0.0) {
                include(levels, drawn_level(cell.ground_m, cell.water));
            }
        }
    }
    // The free ground is between the bases of the two heights (DEEP WATER). Each has a
    // bound of its own: over open sea both ranges are narrow, though the bed is far below the
    // second heights.
    HeightRange free_ground = with_octaves(heights, ground.dx(), patch.level);
    const HeightRange beside_land = with_octaves(second, ground.dx(), patch.level);
    include(free_ground, beside_land.min_m);
    include(free_ground, beside_land.max_m);
    return surface_bound(free_ground, levels);
}

HeightRange with_channels(HeightRange bound, const DetailSource& source, PatchId patch) {
    const Indices along_x = indices_of(patch.x, source.ground->nx(), patch.level);
    const Indices along_y = indices_of(patch.y, source.ground->ny(), patch.level);
    const double spacing = std::ldexp(1.0, patch.level);
    // Where channels move the ground, it is between the base and what they bring it to, and the
    // octaves are on that.
    const HeightRange channels = with_octaves(
        channel_range(
            source, {nearest_cell(along_x.first * spacing), nearest_cell(along_y.first * spacing)},
            {nearest_cell(along_x.last * spacing), nearest_cell(along_y.last * spacing)}),
        source.ground->dx(), patch.level);
    return {.min_m = std::min(bound.min_m, channels.min_m),
            .max_m = std::max(bound.max_m, channels.max_m)};
}

HeightRange tile_level_bound(const DetailSource& source, PatchId patch) {
    return with_channels(level_bound_without_channels(source, patch), source, patch);
}

HeightRange map_level_bound(HeightRange elevations, double dx_m, int level) {
    // A lake's surface is between the lowest and the highest ground, and the sea's is at
    // sea level. A second height is between a cell's own and its water's level.
    HeightRange levels = elevations;
    include(levels, sea_level_m);
    HeightRange ground = with_octaves(levels, dx_m, level);
    // What a channel brings the ground to is a bed or the base's height beside it, both between the
    // same levels, and the channel is cut below that.
    ground.min_m -= channel_middle_depth * channel_most_depth_m;
    return surface_bound(ground, levels);
}

}  // namespace lm
