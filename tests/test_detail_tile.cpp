#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/parallel.hpp"
#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "detail_maps.hpp"
#include "io/heights.hpp"
#include "io/snapshot.hpp"

using Catch::Matchers::WithinAbs;
using lm::patch_quads;

namespace {

bool same_values(const lm::TileValues& a, const lm::TileValues& b) {
    return a.ground_m == b.ground_m && a.level_m == b.level_m &&
           a.water_depth_m == b.water_depth_m && a.sand == b.sand && a.slope_x == b.slope_x &&
           a.slope_y == b.slope_y;
}

bool same_tile(const lm::Tile& a, const lm::Tile& b) {
    return a.patch == b.patch && a.levels.min_m == b.levels.min_m &&
           a.levels.max_m == b.levels.max_m &&
           std::equal(a.vertices.begin(), a.vertices.end(), b.vertices.begin(), b.vertices.end(),
                      [](const lm::TileVertex& x, const lm::TileVertex& y) {
                          return same_values(x.own, y.own) && same_values(x.next, y.next);
                      });
}

const lm::TileVertex& vertex(const lm::Tile& tile, int column, int row) {
    return tile.vertices.at(static_cast<std::size_t>(row * (patch_quads + 1) + column));
}

// How many patches of a level along an axis have quads.
int patches_along(int n, int level) {
    return (lm::level_vertices(n, level) - 2) / patch_quads + 1;
}

// The vertex index of a patch's column along an axis, held at the last.
int held(int patch, int column, int n, int level) {
    return std::min(patch * patch_quads + column, lm::level_vertices(n, level) - 1);
}

// Patches of a level in the corners of the map, beside them and in the middle.
std::vector<lm::PatchId> some_patches(const DetailMap& map, int level) {
    std::vector<lm::PatchId> patches;
    const int across = patches_along(map.ground.nx(), level);
    const int up = patches_along(map.ground.ny(), level);
    for (const int y : {0, 1, up / 2, up - 1}) {
        for (const int x : {0, 1, across / 2, across - 1}) {
            const lm::PatchId patch{level, x, y};
            if (x < across && y < up &&
                std::find(patches.begin(), patches.end(), patch) == patches.end()) {
                patches.push_back(patch);
            }
        }
    }
    return patches;
}

std::vector<DetailMap> maps() {
    std::vector<DetailMap> all;
    all.push_back(wet_map(24, 24, 100.0));
    all.push_back(check_map(10000.0));
    all.push_back(rough_map(2, 2, 100.0));
    all.push_back(wet_map(65, 70, 12.5));
    all.push_back(rough_map(130, 3, 100.0));
    return all;
}

}  // namespace

TEST_CASE("a tile's vertices are the surface at their places", "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        const lm::DetailSource source = map.source();
        const int nx = map.ground.nx();
        const int ny = map.ground.ny();
        for (const int level : {-1, -2, -4}) {
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::Tile tile = lm::make_tile(source, patch);
                REQUIRE(tile.vertices.size() == 33u * 33u);
                // Every fifth vertex, and the last, so on both sides of the diagonals.
                for (int row = 0; row <= patch_quads; row += row == 30 ? 2 : 5) {
                    for (int column = 0; column <= patch_quads; column += column == 30 ? 2 : 5) {
                        const double u =
                            lm::level_vertex_cell(patch.x * patch_quads + column, nx, level);
                        const double v =
                            lm::level_vertex_cell(patch.y * patch_quads + row, ny, level);
                        const lm::GroundPoint want = lm::detail_point(source, level, u, v);
                        const lm::TileValues& own = vertex(tile, column, row).own;
                        REQUIRE(own.ground_m == want.ground_m);
                        REQUIRE(own.level_m == want.level_m);
                        REQUIRE(own.water_depth_m == want.water_depth_m);
                        REQUIRE(own.sand == want.sand);
                    }
                }
            }
        }
    }
}

TEST_CASE("a tile's slopes are Horn's on its level's vertices, and the cells' by water",
          "[detail][tile]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const int level = -2;
    // The whole map at this level.
    const int n = lm::level_vertices(24, level);
    const lm::DetailGround surface(source, level, {0, 0}, {23, 23});
    lm::Field2D<double> ground(n, n, 25.0);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            ground(i, j) = surface.at(0.25 * i, 0.25 * j).ground_m;
        }
    }
    int dry = 0;
    int wet = 0;
    for (int y = 0; y < patches_along(24, level); ++y) {
        for (int x = 0; x < patches_along(24, level); ++x) {
            const lm::Tile tile = lm::make_tile(source, {level, x, y});
            for (int row = 0; row <= patch_quads; ++row) {
                for (int column = 0; column <= patch_quads; ++column) {
                    const int i = held(x, column, 24, level);
                    const int j = held(y, row, 24, level);
                    const double d = surface.dryness(0.25 * i, 0.25 * j);
                    const lm::TileValues& own = vertex(tile, column, row).own;
                    const lm::vec2 want = d == 0.0 ? surface.cells_slopes(0.25 * i, 0.25 * j)
                                                   : lm::mesh_slopes(ground, i, j, 1);
                    if (d == 0.0) {
                        ++wet;
                        REQUIRE(own.slope_x == want.x);
                        REQUIRE(own.slope_y == want.y);
                    } else if (d == 1.0) {
                        ++dry;
                        REQUIRE_THAT(own.slope_x, WithinAbs(want.x, 1e-12));
                        REQUIRE_THAT(own.slope_y, WithinAbs(want.y, 1e-12));
                    }
                }
            }
        }
    }
    CHECK(dry > 1000);
    CHECK(wet > 500);
}

TEST_CASE("tiles of one level agree along the edge they share", "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        const lm::DetailSource source = map.source();
        for (const int level : {-1, -2, -3, lm::detail_finest_level(map.ground.dx())}) {
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::Tile tile = lm::make_tile(source, patch);
                const auto check = [&](lm::PatchId beside, bool east) {
                    const lm::Tile other = lm::make_tile(source, beside);
                    for (int k = 0; k <= patch_quads; ++k) {
                        const lm::TileVertex& a =
                            east ? vertex(tile, patch_quads, k) : vertex(tile, k, patch_quads);
                        const lm::TileVertex& b = east ? vertex(other, 0, k) : vertex(other, k, 0);
                        REQUIRE(same_values(a.own, b.own));
                        REQUIRE(same_values(a.next, b.next));
                    }
                };
                if (patch.x + 1 < patches_along(map.ground.nx(), level)) {
                    check({level, patch.x + 1, patch.y}, true);
                }
                if (patch.y + 1 < patches_along(map.ground.ny(), level)) {
                    check({level, patch.x, patch.y + 1}, false);
                }
            }
        }
    }
}

TEST_CASE("a tile's next level is the coarser tile's own", "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        const lm::DetailSource source = map.source();
        const int nx = map.ground.nx();
        const int ny = map.ground.ny();
        for (const int level : {-2, -3, lm::detail_finest_level(map.ground.dx())}) {
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::Tile fine = lm::make_tile(source, patch);
                const lm::Tile coarse =
                    lm::make_tile(source, {level + 1, patch.x / 2, patch.y / 2});
                for (int row = 0; row <= patch_quads; ++row) {
                    for (int column = 0; column <= patch_quads; ++column) {
                        const int i = held(patch.x, column, nx, level);
                        const int j = held(patch.y, row, ny, level);
                        const lm::TileVertex& at = vertex(fine, column, row);
                        if (i % 2 != 0 || j % 2 != 0) {
                            REQUIRE(same_values(at.next, lm::TileValues{}));
                            continue;
                        }
                        // The same vertex of level + 1, in the patch that covers this one.
                        const lm::TileValues& want =
                            vertex(coarse, i / 2 - patch.x / 2 * patch_quads,
                                   j / 2 - patch.y / 2 * patch_quads)
                                .own;
                        REQUIRE(same_values(at.next, want));
                        // LEVELS: the finer level has the same ground there.
                        REQUIRE(at.own.ground_m == at.next.ground_m);
                        REQUIRE(at.own.level_m == at.next.level_m);
                        REQUIRE(at.own.water_depth_m == at.next.water_depth_m);
                        REQUIRE(at.own.sand == at.next.sand);
                    }
                }
            }
        }
    }
}

TEST_CASE("above level -1 comes level 0's vertex", "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        lm::Field2D<double> water = map.ground;
        for (std::size_t k = 0; k < water.size(); ++k) {
            water.values()[k] = lm::drawn_water(map.fill.lake_depth.values()[k],
                                                map.fill.sea.values()[k] != 0);
        }
        const lm::LodView still{};  // top level 0, so nothing slides
        for (const lm::PatchId patch : some_patches(map, -1)) {
            const lm::Tile tile = lm::make_tile(map.source(), patch);
            for (int row = 0; row <= patch_quads; ++row) {
                for (int column = 0; column <= patch_quads; ++column) {
                    const int i = held(patch.x, column, map.ground.nx(), -1);
                    const int j = held(patch.y, row, map.ground.ny(), -1);
                    if (i % 2 != 0 || j % 2 != 0) {
                        continue;
                    }
                    const lm::PatchVertex cell = lm::patch_vertex(
                        map.ground, water, map.world.sediment, still, {0, 0, 0}, i / 2, j / 2);
                    REQUIRE(same_values(vertex(tile, column, row).next,
                                        {cell.elevation_m, cell.level_m, cell.water_depth_m,
                                         cell.sand, cell.slope_x, cell.slope_y}));
                }
            }
        }
    }
}

TEST_CASE("tiles are the same every time and on any number of threads", "[detail][tile]") {
    const DetailMap map = wet_map(65, 70, 12.5);
    const lm::DetailSource source = map.source();
    std::vector<lm::PatchId> patches;
    for (const int level : {-1, -2, -4}) {
        for (const lm::PatchId patch : some_patches(map, level)) {
            patches.push_back(patch);
        }
    }
    for (const unsigned threads : {1u, 2u, 8u}) {
        lm::set_thread_count(threads);
        const std::vector<lm::Tile> tiles = lm::make_tiles(source, patches);
        lm::set_thread_count(0);
        REQUIRE(tiles.size() == patches.size());
        for (std::size_t k = 0; k < tiles.size(); ++k) {
            REQUIRE(same_tile(tiles[k], lm::make_tile(source, patches[k])));
        }
    }
    CHECK(lm::make_tiles(source, {}).empty());
}

TEST_CASE("a tile's range holds its levels, and its bound holds the range", "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        const lm::DetailSource source = map.source();
        for (int level = -1; level >= lm::detail_finest_level(map.ground.dx()); --level) {
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::Tile tile = lm::make_tile(source, patch);
                double low = vertex(tile, 0, 0).own.level_m;
                double high = low;
                for (int row = 0; row <= patch_quads; ++row) {
                    for (int column = 0; column <= patch_quads; ++column) {
                        const lm::TileVertex& at = vertex(tile, column, row);
                        low = std::min(low, at.own.level_m);
                        high = std::max(high, at.own.level_m);
                        if (held(patch.x, column, map.ground.nx(), level) % 2 == 0 &&
                            held(patch.y, row, map.ground.ny(), level) % 2 == 0) {
                            low = std::min(low, at.next.level_m);
                            high = std::max(high, at.next.level_m);
                        }
                    }
                }
                REQUIRE(tile.levels.min_m == low);
                REQUIRE(tile.levels.max_m == high);
                const lm::HeightRange bound = lm::tile_level_bound(source, patch);
                REQUIRE(bound.min_m <= low);
                REQUIRE(bound.max_m >= high);
            }
        }
    }
}

TEST_CASE("a patch with no quads on the map is refused", "[detail][tile]") {
    const DetailMap map = rough_map(65, 70, 100.0);
    const lm::DetailSource source = map.source();
    // 64 cells of 4 quads are 8 patches exactly; 69 cells need a ninth.
    CHECK_NOTHROW(lm::make_tile(source, {-2, 7, 8}));
    for (const lm::PatchId patch : {lm::PatchId{-2, 8, 0}, {-2, 0, 9}, {-2, -1, 0}, {0, 0, 0},
                                    {-15, 0, 0}, {-2, 1 << 30, 0}}) {
        CHECK_THROWS_AS(lm::make_tile(source, patch), std::invalid_argument);
        CHECK_THROWS_AS(lm::tile_level_bound(source, patch), std::invalid_argument);
    }
    // Past the map's end a tile repeats the last vertex.
    const lm::Tile last = lm::make_tile(source, {-2, 7, 8});
    CHECK(same_values(vertex(last, 5, patch_quads).own, vertex(last, 5, 20).own));
    CHECK(same_values(vertex(last, 5, patch_quads).next, vertex(last, 5, 20).next));
}

TEST_CASE("the mean of a tile's vertices nears the cell's height", "[detail][tile]") {
    const DetailMap map = rough_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    for (int level = -1; level >= -7; --level) {
        std::map<std::pair<int, int>, lm::Tile> tiles;
        const auto ground = [&](int kx, int ky) {
            const std::pair<int, int> at{kx / patch_quads, ky / patch_quads};
            auto found = tiles.find(at);
            if (found == tiles.end()) {
                found = tiles.emplace(at, lm::make_tile(source, {level, at.first, at.second})).first;
            }
            return vertex(found->second, kx % patch_quads, ky % patch_quads).own.ground_m;
        };
        const int per_cell = 1 << -level;
        double worst = 0.0;
        for (const int j : {3, 12, 20}) {
            for (const int i : {3, 12, 20}) {
                // The trapezoid rule on the vertices from border to border.
                double sum = 0.0;
                for (int b = 0; b <= per_cell; ++b) {
                    for (int a = 0; a <= per_cell; ++a) {
                        const double weight = (a == 0 || a == per_cell ? 0.5 : 1.0) *
                                              (b == 0 || b == per_cell ? 0.5 : 1.0);
                        sum += weight * ground(i * per_cell - per_cell / 2 + a,
                                               j * per_cell - per_cell / 2 + b);
                    }
                }
                worst = std::max(worst, std::abs(sum / (per_cell * per_cell) - map.ground(i, j)));
            }
        }
        UNSCOPED_INFO("level " << level << ": a cell's vertex mean is off by up to " << worst
                               << " m");
        if (level == -7) {
            CHECK(worst < 0.05);
        }
    }
}

TEST_CASE("lmcli tile writes the library's bits", "[detail][tile]") {
    const DetailMap map = check_map(0.0);  // with rock layers, so from a snapshot
    const std::filesystem::path dir = LM_TEST_TMP_DIR;
    const std::filesystem::path snapshot = dir / "tile-world.lmsnap";
    const std::filesystem::path out = dir / "tile.f64";
    lm::write_snapshot(snapshot, lm::to_snapshot(map.world, ""));
    const lm::PatchId patch{-3, 5, 9};
    const std::string command = std::string("\"") + LM_LMCLI + "\" tile \"" + LM_SOURCE_DIR +
                                "/configs/check-64.toml\" --from \"" + snapshot.string() +
                                "\" --level -3 --x 5 --y 9 --out \"" + out.string() +
                                "\" > /dev/null";
    REQUIRE(std::system(command.c_str()) == 0);
    lm::Field2D<double> written(patch_quads + 1, patch_quads + 1, 1.0);
    lm::read_heights(out, written);
    const lm::Tile tile = lm::make_tile(map.source(), patch);
    for (std::size_t k = 0; k < written.size(); ++k) {
        REQUIRE(written.values()[k] == tile.vertices[k].own.ground_m);
    }
}
