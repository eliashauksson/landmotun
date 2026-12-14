#include "detail_command.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/field2d.hpp"
#include "core/parallel.hpp"
#include "core/timer.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "io/config.hpp"
#include "io/heights.hpp"
#include "io/preview.hpp"
#include "run_command.hpp"
#include "sim/depressions.hpp"
#include "sim/hillshade.hpp"
#include "sim/world.hpp"

namespace lmcli {
namespace {

namespace fs = std::filesystem;

constexpr int max_picture_side = 4096;

// A world with what its detail is made from.
struct DetailWorld {
    lm::World world;
    lm::Field2D<double> ground;
    lm::DepressionFill fill;

    DetailWorld(const fs::path& config_path, const std::optional<fs::path>& from) {
        const lm::Config config = lm::load_config(config_path);
        world = start_world(from, config).world;
        ground = world.elevation();
        fill = lm::fill_depressions(ground, config.boundary);
    }

    lm::DetailSource source() const { return lm::detail_source(world, ground, fill); }
};

// The milliseconds that make_tiles takes per tile, over `passes` times the patches.
double milliseconds_per_tile(const lm::DetailSource& source,
                             std::span<const lm::PatchId> patches, int passes) {
    const auto start = std::chrono::steady_clock::now();
    for (int pass = 0; pass < passes; ++pass) {
        lm::make_tiles(source, patches);
    }
    return 1000.0 * lm::seconds_since(start) / (passes * static_cast<double>(patches.size()));
}

// How far holding the ground at shores (SHORES, detail/ground.hpp) moves the means of
// the cells of one kind.
struct HeldCells {
    std::size_t cells = 0;
    std::size_t held = 0;
    double sum_squares_m2 = 0.0;
    double largest_m = 0.0;

    void add(const HeldCells& other) {
        cells += other.cells;
        held += other.held;
        sum_squares_m2 += other.sum_squares_m2;
        largest_m = std::max(largest_m, other.largest_m);
    }
};

constexpr std::array<const char*, 3> held_kinds = {"shore cells", "wet cells beside land",
                                                   "other wet cells"};
using HeldByKind = std::array<HeldCells, held_kinds.size()>;

// One cell, from the level's points within it.
void add_cell(const lm::DetailGround& surface, int per_cell, int i, int j, HeldByKind& kinds) {
    const double side = surface.side(i, j);
    if (side < 0.0) {
        return;
    }
    bool beside_land = false;
    for (int dj = -1; dj <= 1; ++dj) {
        for (int di = -1; di <= 1; ++di) {
            beside_land = beside_land || surface.side(i + di, j + dj) < 1.0;
        }
    }
    bool held = false;
    double moved_m = 0.0;
    for (int b = 0; b < per_cell; ++b) {
        for (int a = 0; a < per_cell; ++a) {
            const double u = i - 0.5 + static_cast<double>(a) / per_cell;
            const double v = j - 0.5 + static_cast<double>(b) / per_cell;
            const double by = surface.at(u, v).ground_m - surface.free_ground(u, v);
            held = held || by != 0.0;
            moved_m += by;
        }
    }
    moved_m = std::abs(moved_m) / (per_cell * per_cell);
    const std::size_t kind = side < 1.0 ? 0 : beside_land ? 1 : 2;
    kinds[kind].add({.cells = 1,
                     .held = held ? 1u : 0u,
                     .sum_squares_m2 = moved_m * moved_m,
                     .largest_m = moved_m});
}

// The cells from `first` to `last`, both included.
HeldByKind held_cells(const lm::DetailSource& source, int level, lm::CellIndex first,
                      lm::CellIndex last) {
    std::vector<HeldByKind> rows(static_cast<std::size_t>(last.j - first.j + 1));
    lm::parallel_for(rows.size(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t row = begin; row < end; ++row) {
            const int j = first.j + static_cast<int>(row);
            const lm::DetailGround surface(source, level, {first.i - 1.0, j - 1.0},
                                           {last.i + 1.0, j + 1.0});
            for (int i = first.i; i <= last.i; ++i) {
                add_cell(surface, 1 << -level, i, j, rows[row]);
            }
        }
    });
    HeldByKind total;
    for (const HeldByKind& row : rows) {
        for (std::size_t kind = 0; kind < total.size(); ++kind) {
            total[kind].add(row[kind]);
        }
    }
    return total;
}

}  // namespace

int cmd_tile(const fs::path& config_path, const std::optional<fs::path>& from,
             lm::PatchId patch, const fs::path& out_path) {
    const DetailWorld detail(config_path, from);
    const lm::Tile tile = lm::make_tile(detail.source(), patch);
    const double spacing_m = std::ldexp(detail.ground.dx(), patch.level);
    lm::Field2D<double> ground(lm::patch_quads + 1, lm::patch_quads + 1, spacing_m);
    for (std::size_t k = 0; k < tile.vertices.size(); ++k) {
        ground.values()[k] = tile.vertices[k].own.ground_m;
    }
    if (!out_path.parent_path().empty()) {
        fs::create_directories(out_path.parent_path());
    }
    lm::write_heights(out_path, ground);
    const auto cell = [&](int index, int n) {
        return lm::level_vertex_cell(index * lm::patch_quads, n, patch.level);
    };
    const int nx = detail.ground.nx();
    const int ny = detail.ground.ny();
    std::cout << "wrote " << out_path.string() << '\n'
              << "tile (" << patch.level << ", " << patch.x << ", " << patch.y << "), "
              << spacing_m << " m between points\n"
              << "from cell coordinate (" << cell(patch.x, nx) << ", " << cell(patch.y, ny)
              << ") to (" << cell(patch.x + 1, nx) << ", " << cell(patch.y + 1, ny) << ")\n"
              << "drawn levels " << tile.levels.min_m << " to " << tile.levels.max_m << " m\n";
    return 0;
}

int cmd_detail(const fs::path& config_path, const std::optional<fs::path>& from, int level,
               lm::CellIndex first, lm::CellIndex last, const fs::path& out_dir) {
    if (level >= 0 || level < lm::detail_deepest_level) {
        throw std::runtime_error("--level must be -14 to -1");
    }
    const DetailWorld detail(config_path, from);
    if (!(detail.ground.in_bounds(first.i, first.j) && detail.ground.in_bounds(last.i, last.j) &&
          first.i < last.i && first.j < last.j)) {
        throw std::runtime_error("--cells: needs I0 < I1 and J0 < J1, inside the map");
    }
    const int per_cell = 1 << -level;
    if (std::max(last.i - first.i, last.j - first.j) > (max_picture_side - 1) / per_cell) {
        throw std::runtime_error("--cells: more than " + std::to_string(max_picture_side) +
                                 " points a side at this level");
    }

    // The patches that cover the picture, row by row.
    const lm::CellIndex from_vertex{first.i * per_cell, first.j * per_cell};
    const lm::CellIndex to_vertex{last.i * per_cell, last.j * per_cell};
    const lm::CellIndex from_patch{from_vertex.i / lm::patch_quads,
                                   from_vertex.j / lm::patch_quads};
    const lm::CellIndex to_patch{(to_vertex.i - 1) / lm::patch_quads,
                                 (to_vertex.j - 1) / lm::patch_quads};
    std::vector<lm::PatchId> patches;
    for (int y = from_patch.j; y <= to_patch.j; ++y) {
        for (int x = from_patch.i; x <= to_patch.i; ++x) {
            patches.push_back({level, x, y});
        }
    }
    const lm::DetailSource source = detail.source();
    const std::vector<lm::Tile> tiles = lm::make_tiles(source, patches);

    const double spacing_m = std::ldexp(detail.ground.dx(), level);
    lm::Field2D<double> levels(to_vertex.i - from_vertex.i + 1, to_vertex.j - from_vertex.j + 1,
                               spacing_m, detail.ground.cell_x(first.i) - 0.5 * spacing_m,
                               detail.ground.cell_y(first.j) - 0.5 * spacing_m);
    for (const lm::Tile& tile : tiles) {
        for (int row = 0; row <= lm::patch_quads; ++row) {
            for (int column = 0; column <= lm::patch_quads; ++column) {
                const int i = tile.patch.x * lm::patch_quads + column - from_vertex.i;
                const int j = tile.patch.y * lm::patch_quads + row - from_vertex.j;
                if (levels.in_bounds(i, j)) {
                    levels(i, j) = tile.vertices[static_cast<std::size_t>(
                                                     row * (lm::patch_quads + 1) + column)]
                                       .own.level_m;
                }
            }
        }
    }
    const lm::Field2D<double> shade = lm::hillshade(levels);
    for (const fs::path& path : lm::write_pictures(out_dir, levels, shade)) {
        std::cout << "wrote " << path.string() << '\n';
    }
    std::cout << "level " << level << ", " << spacing_m << " m between points, " << levels.nx()
              << " x " << levels.ny() << " points, " << tiles.size() << " tiles\n";

    const HeldByKind held = held_cells(source, level, first, last);
    for (std::size_t kind = 0; kind < held.size(); ++kind) {
        const HeldCells& cells = held[kind];
        std::cout << held_kinds[kind] << ": " << cells.held << " of " << cells.cells
                  << " held at the water level";
        if (cells.held > 0) {
            std::cout << ", their means off by "
                      << std::sqrt(cells.sum_squares_m2 / static_cast<double>(cells.held))
                      << " m rms, " << cells.largest_m << " m at most";
        }
        std::cout << '\n';
    }

    // About 400 tiles, for a steady figure whatever the size of the picture.
    const std::span<const lm::PatchId> timed =
        std::span(patches).first(std::min<std::size_t>(patches.size(), 400));
    const int passes = 1 + 400 / static_cast<int>(timed.size());
    lm::set_thread_count(1);
    const double one_thread = milliseconds_per_tile(source, timed, passes);
    lm::set_thread_count(0);
    const double all_threads = milliseconds_per_tile(source, timed, passes);
    std::cout << "time per tile: " << one_thread << " ms on one thread, " << all_threads
              << " ms on all\n";
    return 0;
}

}  // namespace lmcli
