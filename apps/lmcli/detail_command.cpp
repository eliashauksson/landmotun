#include "detail_command.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/field2d.hpp"
#include "core/parallel.hpp"
#include "core/sea_level.hpp"
#include "core/timer.hpp"
#include "detail/ground.hpp"
#include "detail/source.hpp"
#include "detail/tile.hpp"
#include "detail_figures.hpp"
#include "io/config.hpp"
#include "io/heights.hpp"
#include "io/preview.hpp"
#include "run_command.hpp"
#include "sim/drainage.hpp"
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
    lm::GroundWater water;

    DetailWorld(const fs::path& config_path, const std::optional<fs::path>& from) {
        const lm::Config config = lm::load_config(config_path);
        world = start_world(from, config).world;
        lm::refuse_moving_sea(world);
        ground = world.elevation();
        std::vector<lm::Timing> timings;
        water = lm::ground_water(ground, config.boundary,
                                 lm::sea_level_at(world.sea, world.time_s),
                                 world.forcing.rain_m_per_yr, timings);
    }

    lm::DetailSource source() const { return lm::detail_source(world, ground, water); }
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

    print_detail_figures(source, level, first, last);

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
