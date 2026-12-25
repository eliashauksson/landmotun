#pragma once

// What the tests of patches on both sides of level 0 share: where patches meet, and
// which vertices they draw there.

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/math.hpp"
#include "core/rng.hpp"
#include "core/terrain_lod.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"

// Whether a square is ready (choose_ready): this share of them, drawn by its name and the
// seed.
struct RandomlyReady {
    std::uint64_t seed;
    double share;

    bool operator()(lm::PatchId square) const {
        lm::Xoshiro256ss rng(seed + 1000003 * lm::PatchIdHash{}(square));
        return rng.uniform01() < share;
    }
};

// How many patches of a level along an axis have quads.
inline int patches_along(int n, int level) {
    return (lm::level_vertices(n, level) - 2) / lm::patch_quads + 1;
}

// The cells a patch spans along one axis, first and last.
inline std::pair<double, double> span_of(int level, int index, int n) {
    return {lm::level_vertex_cell(index * lm::patch_quads, n, level),
            lm::level_vertex_cell((index + 1) * lm::patch_quads, n, level)};
}

// Every field but the slide, bit for bit.
inline bool same_vertex(const lm::PatchVertex& a, const lm::PatchVertex& b) {
    return a.cell == b.cell && a.elevation_m == b.elevation_m && a.level_m == b.level_m &&
           a.water_depth_m == b.water_depth_m && a.slope_x == b.slope_x &&
           a.slope_y == b.slope_y && a.sand == b.sand && a.gravel == b.gravel;
}

// The vertices a patch draws along the part of one of its sides that lies at cell
// `at` of one axis, between cells first and last of the other: where they are drawn,
// in order, without doubles. vertical: the side runs north. vertex(patch, column, row)
// gives a lm::PatchVertex.
template <typename Vertex>
std::vector<lm::PatchVertex> side_vertices(const Vertex& vertex, const lm::MapExtent& map,
                                           lm::PatchId patch, bool vertical, double at,
                                           double first, double last) {
    const int across_index = vertical ? patch.x : patch.y;
    const int along_index = vertical ? patch.y : patch.x;
    const int across_cells = vertical ? map.nx : map.ny;
    const int along_cells = vertical ? map.ny : map.nx;
    const int across = span_of(patch.level, across_index, across_cells).first == at
                           ? 0
                           : lm::patch_quads;
    std::vector<lm::PatchVertex> side;
    for (int k = 0; k <= lm::patch_quads; ++k) {
        const double cell =
            lm::level_vertex_cell(along_index * lm::patch_quads + k, along_cells, patch.level);
        if (cell < first || cell > last) {
            continue;
        }
        const lm::PatchVertex v =
            vertical ? vertex(patch, across, k) : vertex(patch, k, across);
        if (side.empty() || !(side.back().cell == v.cell)) {
            side.push_back(v);
        }
    }
    return side;
}

// Calls use(a, b, vertical, at, first, last) for every two patches that share part of
// a side, a being the western or southern one.
template <typename Use>
void for_neighbours(const std::vector<lm::PatchId>& patches, const lm::MapExtent& map, Use use) {
    for (const lm::PatchId a : patches) {
        const auto [a_west, a_east] = span_of(a.level, a.x, map.nx);
        const auto [a_south, a_north] = span_of(a.level, a.y, map.ny);
        for (const lm::PatchId b : patches) {
            const auto [b_west, b_east] = span_of(b.level, b.x, map.nx);
            const auto [b_south, b_north] = span_of(b.level, b.y, map.ny);
            const double south = std::max(a_south, b_south);
            const double north = std::min(a_north, b_north);
            const double west = std::max(a_west, b_west);
            const double east = std::min(a_east, b_east);
            if (a_east == b_west && south < north) {
                use(a, b, true, a_east, south, north);
            }
            if (a_north == b_south && west < east) {
                use(a, b, false, a_north, west, east);
            }
        }
    }
}

// Whether one of the clip planes that lm::patch_in_view tests has every vertex of the
// patch outside it. vertex is as in side_vertices, and the matrix takes positions
// relative to anchor.
template <typename Vertex>
bool outside_one_plane(const Vertex& vertex, const lm::MapExtent& map, lm::PatchId patch,
                       const lm::mat4& matrix, const lm::vec3& anchor, double exaggeration) {
    bool left = true, right = true, below = true, above = true, nearer = true;
    for (int row = 0; row <= lm::patch_quads; ++row) {
        for (int column = 0; column <= lm::patch_quads; ++column) {
            const lm::PatchVertex v = vertex(patch, column, row);
            const lm::WorldPoint at = lm::cell_place(map, v.cell);
            const lm::vec4 clip =
                matrix * lm::vec4{at.x - anchor.x, at.y - anchor.y,
                                  v.level_m * exaggeration - anchor.z, 1.0};
            left = left && clip.x < -clip.w;
            right = right && clip.x > clip.w;
            below = below && clip.y < -clip.w;
            above = above && clip.y > clip.w;
            nearer = nearer && clip.z > clip.w;  // the depth is reversed
        }
    }
    return left || right || below || above || nearer;
}
