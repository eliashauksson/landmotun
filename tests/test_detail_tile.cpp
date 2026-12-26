#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "detail_maps.hpp"
#include "detail_rivers.hpp"
#include "detail_shores.hpp"
#include "io/heights.hpp"
#include "io/snapshot.hpp"
#include "patch_edges.hpp"

using Catch::Matchers::WithinAbs;
using lm::patch_quads;

namespace {

const lm::TileVertex& vertex(const lm::Tile& tile, int column, int row) {
    return tile.vertices.at(static_cast<std::size_t>(row * (patch_quads + 1) + column));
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

// What the vertex shader gives the vertices of patches on both sides of level 0.
struct Drawn {
    const DetailMap& map;
    lm::LodView view;
    lm::Field2D<double> water = map.water();
    lm::Field2D<double> gravel = lm::cell_gravels(map.source());
    lm::MapExtent extent = map.extent();
    std::map<std::tuple<int, int, int>, lm::Tile> tiles = {};
    std::unordered_map<lm::PatchId, unsigned, lm::PatchIdHash> coarser = {};  // 0 if not here

    void make(const std::vector<lm::PatchId>& patches) {
        std::vector<lm::PatchId> fine;
        std::ranges::copy_if(patches, std::back_inserter(fine),
                             [](lm::PatchId patch) { return patch.level < 0; });
        for (lm::Tile& tile : lm::make_tiles(map.source(), fine)) {
            const lm::PatchId patch = tile.patch;
            tiles.emplace(std::tuple{patch.level, patch.x, patch.y}, std::move(tile));
        }
    }
    lm::PatchVertex operator()(lm::PatchId patch, int column, int row) const {
        if (patch.level >= 0) {
            return lm::patch_vertex(map.ground, water, map.world.sediment, gravel, view, patch,
                                    column, row, map.fill.sea_level_m);
        }
        const auto bits = coarser.find(patch);
        return lm::tile_vertex(tiles.at({patch.level, patch.x, patch.y}), view, extent,
                               bits == coarser.end() ? 0u : bits->second, column, row);
    }
};

std::vector<DetailMap> maps() {
    std::vector<DetailMap> all;
    all.push_back(wet_map(24, 24, 100.0));
    all.push_back(check_map(10000.0));
    all.push_back(rough_map(2, 2, 100.0));
    all.push_back(wet_map(65, 70, 12.5));
    all.push_back(rough_map(130, 3, 100.0));
    all.push_back(two_levels_map());
    all.push_back(steep_bank_map());
    for (RiverMap& one : channel_and_floor_maps()) {
        all.push_back(std::move(one.map));
    }
    all.push_back(moved(wet_map(24, 24, 100.0), -60.0));  // with a low sea
    all.push_back(moved(delta_front_map(25.0, 55.0), -60.0));
    return all;
}

// And those for the bounds, where deep water and the land beside it set them.
std::vector<DetailMap> bound_maps() {
    std::vector<DetailMap> all = maps();
    all.push_back(delta_front_map(100.0, 55.0));
    all.push_back(delta_front_map(25.0, 55.0));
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
                        REQUIRE(own.gravel == want.gravel);
                    }
                }
            }
        }
    }
}

TEST_CASE("a tile's slopes are Horn's on its level's vertices", "[detail][tile]") {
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
                    const lm::TileValues& own = vertex(tile, column, row).own;
                    const lm::vec2 want = lm::mesh_slopes(ground, i, j, 1);
                    REQUIRE_THAT(own.slope_x, WithinAbs(want.x, 1e-12));
                    REQUIRE_THAT(own.slope_y, WithinAbs(want.y, 1e-12));
                    ++(own.water_depth_m > 0.0 ? wet : dry);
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
                        REQUIRE(at.own.gravel == at.next.gravel);
                    }
                }
            }
        }
    }
}

TEST_CASE("above level -1 comes level 0's vertex", "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        const lm::Field2D<double> water = map.water();
        const lm::Field2D<double> gravel = lm::cell_gravels(map.source());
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
                        map.ground, water, map.world.sediment, gravel, still, {0, 0, 0}, i / 2,
                        j / 2, map.fill.sea_level_m);
                    REQUIRE(same_values(vertex(tile, column, row).next,
                                        {cell.elevation_m, cell.level_m, cell.water_depth_m,
                                         cell.sand, cell.gravel, cell.slope_x, cell.slope_y}));
                }
            }
        }
    }
}

// The no-crack test of test_terrain_lod.cpp, for the levels below 0 and the border of
// level 0.
TEST_CASE("patches with tiles give the same vertices along the edges they share",
          "[detail][tile]") {
    std::map<int, std::size_t> steps;  // neighbours of unequal level, by the finer one
    std::size_t sliding = 0;
    const auto check = [&](const DetailMap& map, lm::vec2 eye, int floor) {
        const lm::MapExtent extent = map.extent();
        Drawn drawn{.map = map,
                    .view = {.eye = lm::cell_place(extent, eye),
                             .height_m = 0.0,
                             .range0_m = lm::lod_min_range_quads * extent.dx,
                             .top_level = lm::top_level(extent.nx, extent.ny),
                             .floor_level = floor}};
        const std::vector<lm::PatchId> patches = lm::choose_patches(drawn.view, extent);
        drawn.make(patches);
        std::size_t unequal = 0;
        for_neighbours(patches, extent,
                       [&](lm::PatchId a, lm::PatchId b, bool vertical, double at, double first,
                           double last) {
                           const auto on_a =
                               side_vertices(drawn, extent, a, vertical, at, first, last);
                           const auto on_b =
                               side_vertices(drawn, extent, b, vertical, at, first, last);
                           unequal += std::ranges::equal(on_a, on_b, same_vertex) ? 0u : 1u;
                           for (const lm::PatchVertex& v : on_a) {
                               sliding += v.slide > 0.0 && v.slide < 1.0 ? 1u : 0u;
                           }
                           if (a.level != b.level) {
                               ++steps[std::min(a.level, b.level)];
                           }
                       });
        CAPTURE(extent.nx, extent.ny, eye.x, eye.y, floor);
        CHECK(unequal == 0);
    };
    const DetailMap small = wet_map(24, 24, 100.0);
    check(small, {11.3, 10.8}, -7);
    check(small, {1.2, 22.0}, -5);
    // Long enough for level 0 and level 1 as well, over the lakes and the coast.
    const DetailMap wide = wet_map(300, 20, 100.0);
    check(wide, {160.4, 7.7}, -2);
    check(wide, {146.2, 11.9}, -1);
    check(rough_map(400, 3, 12.5), {10.0, 1.0}, -4);
    // Beside a river on a floor with gravel.
    check(with_floors(outlet_map()), {12.3, 12.4}, -5);
    for (int level = -7; level <= 0; ++level) {
        CAPTURE(level);
        CHECK(steps[level] > 0);
    }
    CHECK(sliding > 1000);
}

// The same with tiles missing at random, so that patches meet nearer to the eye than
// their distance would put it. Also at the corners, where up to four patches meet.
TEST_CASE("patches with tiles missing give the same vertices along the edges they share",
          "[detail][tile]") {
    std::map<int, std::size_t> held;  // vertices held on a border, by their patch's level
    std::size_t corners = 0;
    std::uint64_t seed = 1;
    // Every square above level random_from is ready, and this share of the others.
    const auto check = [&](const DetailMap& map, lm::vec2 eye, int floor, double share,
                           int random_from = -1) {
        const lm::MapExtent extent = map.extent();
        Drawn drawn{.map = map,
                    .view = {.eye = lm::cell_place(extent, eye),
                             .height_m = 0.0,
                             .range0_m = lm::lod_min_range_quads * extent.dx,
                             .top_level = lm::top_level(extent.nx, extent.ny),
                             .floor_level = floor}};
        ++seed;
        std::vector<lm::PatchId> patches;
        for (const lm::ChosenPatch& one :
             lm::choose_ready(drawn.view, extent, {}, [&](lm::PatchId square) {
                 return square.level > random_from || RandomlyReady{seed, share}(square);
             })) {
            patches.push_back(one.patch);
            drawn.coarser.emplace(one.patch, one.coarser);
        }
        drawn.make(patches);
        std::size_t unequal = 0;
        for_neighbours(patches, extent,
                       [&](lm::PatchId a, lm::PatchId b, bool vertical, double at, double first,
                           double last) {
                           unequal += std::ranges::equal(
                                          side_vertices(drawn, extent, a, vertical, at, first,
                                                        last),
                                          side_vertices(drawn, extent, b, vertical, at, first,
                                                        last),
                                          same_vertex)
                                          ? 0u
                                          : 1u;
                       });
        // Every vertex by its place before it slides. Those of a coarser patch that the
        // finer one slides away from are met by its sides above.
        std::map<std::pair<double, double>, std::vector<lm::PatchVertex>> at_corner;
        for (const lm::PatchId patch : patches) {
            for (const int row : {0, patch_quads}) {
                for (const int column : {0, patch_quads}) {
                    const std::pair place{
                        lm::level_vertex_cell(patch.x * patch_quads + column, extent.nx,
                                              patch.level),
                        lm::level_vertex_cell(patch.y * patch_quads + row, extent.ny,
                                              patch.level)};
                    at_corner[place].push_back(drawn(patch, column, row));
                }
            }
            if (patch.level >= 0) {
                continue;
            }
            const unsigned bits = drawn.coarser.at(patch);
            for (int k = 0; k <= patch_quads; ++k) {
                for (const auto& [column, row] :
                     {std::pair{k, 0}, {k, patch_quads}, {0, k}, {patch_quads, k}}) {
                    if (lm::touches_coarser(bits, column, row)) {
                        const lm::PatchVertex v = drawn(patch, column, row);
                        unequal += v.slide == 1.0 ? 0u : 1u;
                        const lm::PatchVertex free =
                            lm::tile_vertex(drawn.tiles.at({patch.level, patch.x, patch.y}),
                                            drawn.view, extent, 0u, column, row);
                        held[patch.level] += free.slide < 1.0 ? 1u : 0u;
                    }
                }
            }
        }
        for (const auto& [place, vertices] : at_corner) {
            for (const lm::PatchVertex& v : vertices) {
                unequal += same_vertex(v, vertices.front()) ? 0u : 1u;
            }
            corners += vertices.size() == 4 ? 1u : 0u;
        }
        CAPTURE(extent.nx, extent.ny, eye.x, eye.y, floor, share, seed);
        CHECK(unequal == 0);
    };
    const DetailMap small = wet_map(24, 24, 100.0);
    const DetailMap wide = wet_map(300, 20, 100.0);
    const DetailMap strip = rough_map(400, 3, 12.5);
    for (const double share : {0.4, 0.8, 0.95}) {
        check(small, {11.3, 10.8}, -7, share);
        check(small, {12.6, 4.1}, -7, share, -6);
        check(small, {1.2, 22.0}, -5, share);
        check(wide, {160.4, 7.7}, -2, share);
        check(wide, {146.2, 11.9}, -1, share);
        check(strip, {10.0, 1.0}, -4, share);
    }
    // Beside a river on a floor with gravel. Last, as every check takes the next seed.
    const DetailMap floors = with_floors(outlet_map());
    for (const double share : {0.4, 0.8, 0.95}) {
        check(floors, {12.3, 12.4}, -5, share);
    }
    for (int level = -7; level <= -1; ++level) {
        CAPTURE(level);
        CHECK(held[level] > 0);
    }
    CHECK(corners > 100);
}

TEST_CASE("a forced vertex is the next level's own, at level -1 the cell's", "[detail][tile]") {
    std::size_t with_gravel = 0;
    for (const DetailMap& map : {wet_map(65, 70, 100.0), with_floors(outlet_map())}) {
        const lm::MapExtent extent = map.extent();
        for (const int level : {-1, -2, -5}) {
            // So near that nothing slides by its distance.
            Drawn near{.map = map,
                       .view = {.eye = lm::map_centre(extent),
                                .height_m = 0.0,
                                .range0_m = 1e12,
                                .top_level = 30,
                                .floor_level = level}};
            Drawn forced = near;
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::PatchId parent = lm::above(patch);
                near.make({patch, parent});
                forced.make({patch});
                forced.coarser[patch] = lm::coarser_bit(-1, 0);  // the square to the west
                for (int row = 0; row <= patch_quads; ++row) {
                    const int i = held(patch.x, 0, extent.nx, level);
                    const int j = held(patch.y, row, extent.ny, level);
                    const lm::PatchVertex v = forced(patch, 0, row);
                    REQUIRE(v.slide == 1.0);
                    with_gravel += v.gravel > 0.0 ? 1u : 0u;
                    REQUIRE(same_vertex(v, near(parent, i / 2 - parent.x * patch_quads,
                                                j / 2 - parent.y * patch_quads)));
                    for (const int column : {1, 15, patch_quads}) {
                        const lm::PatchVertex free = forced(patch, column, row);
                        REQUIRE(free.slide == 0.0);
                        REQUIRE(same_vertex(free, near(patch, column, row)));
                    }
                }
            }
        }
    }
    CHECK(with_gravel > 0);
}

TEST_CASE("a fully slid tile is the next level's mesh, and the last cell stays",
          "[detail][tile]") {
    for (const DetailMap& map : maps()) {
        const lm::MapExtent extent = map.extent();
        for (const int level : {-1, -2, -5}) {
            Drawn slid{.map = map,
                       .view = {.eye = lm::map_centre(extent),
                                .height_m = 1e6,
                                .range0_m = 1000.0,
                                .top_level = 30,
                                .floor_level = level}};
            // Nothing slides on the next level here.
            Drawn still{.map = map,
                        .view = {.eye = lm::map_centre(extent),
                                 .height_m = 0.0,
                                 .range0_m = 1e12,
                                 .top_level = 30,
                                 .floor_level = level + 1}};
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::PatchId parent = lm::above(patch);
                slid.make({patch});
                still.make({parent});
                for (int row = 0; row <= patch_quads; ++row) {
                    for (int column = 0; column <= patch_quads; ++column) {
                        const int i = held(patch.x, column, extent.nx, level);
                        const int j = held(patch.y, row, extent.ny, level);
                        const lm::PatchVertex v = slid(patch, column, row);
                        REQUIRE(v.slide == 1.0);
                        REQUIRE(same_vertex(v, still(parent, i / 2 - parent.x * patch_quads,
                                                     j / 2 - parent.y * patch_quads)));
                        if (i == lm::level_vertices(extent.nx, level) - 1) {
                            REQUIRE(v.cell.x == extent.nx - 1);
                        }
                        if (j == lm::level_vertices(extent.ny, level) - 1) {
                            REQUIRE(v.cell.y == extent.ny - 1);
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("a tile culled by its range or its bound has every vertex outside one clip plane",
          "[detail][tile]") {
    constexpr double exaggeration = 3.0;
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::MapExtent extent = map.extent();
    const auto times = [](lm::HeightRange levels) {
        return lm::HeightRange{levels.min_m * exaggeration, levels.max_m * exaggeration};
    };
    // At the two ends of the slide and between them.
    const auto slid = [&](double height_m, double range0_m) {
        return lm::LodView{.eye = lm::map_centre(extent),
                           .height_m = height_m,
                           .range0_m = range0_m,
                           .top_level = 30,
                           .floor_level = -7};
    };
    lm::Xoshiro256ss rng(11);
    std::size_t culled = 0;
    std::size_t kept = 0;
    std::size_t wrong = 0;
    for (const int level : {-1, -3, -5}) {
        const std::vector<lm::PatchId> patches = some_patches(map, level);
        const std::vector<lm::Tile> tiles = lm::make_tiles(source, patches);
        for (int n = 0; n < 40; ++n) {
            lm::OrbitCamera camera;
            camera.target = {extent.origin_x + rng.uniform01() * extent.nx * extent.dx,
                             extent.origin_y + rng.uniform01() * extent.ny * extent.dx,
                             300.0 * rng.uniform01()};
            camera.azimuth_deg = 360.0 * rng.uniform01();
            camera.elevation_deg = 1.0 + 88.0 * rng.uniform01();
            camera.distance_m = 50.0 * std::pow(20.0, rng.uniform01());
            const lm::vec3 anchor = lm::anchor_position(
                extent, lm::anchor_cell(extent, {camera.target.x, camera.target.y}));
            const lm::mat4 matrix = lm::view_projection(camera, 4.0 / 3.0, anchor);
            for (std::size_t k = 0; k < tiles.size(); ++k) {
                const auto in_view = [&](lm::HeightRange levels) {
                    return lm::patch_in_view(patches[k], extent, times(levels), matrix, anchor);
                };
                const bool by_bound = in_view(lm::tile_level_bound(source, patches[k]));
                // The wider range keeps what the narrower one does.
                wrong += in_view(tiles[k].levels) && !by_bound ? 1u : 0u;
                if (in_view(tiles[k].levels)) {
                    ++kept;
                    continue;
                }
                ++culled;
                for (const lm::LodView& view :
                     {slid(0.0, 1e12), slid(1e6, 1000.0),
                      slid(std::ldexp(1e7, level) * 0.825, 1e7)}) {
                    const auto vertex = [&](lm::PatchId, int column, int row) {
                        return lm::tile_vertex(tiles[k], view, extent, 0u, column, row);
                    };
                    wrong += outside_one_plane(vertex, extent, patches[k], matrix, anchor,
                                               exaggeration)
                                 ? 0u
                                 : 1u;
                }
            }
        }
    }
    CHECK(wrong == 0);
    CHECK(culled > 100);
    CHECK(kept > 100);
}

TEST_CASE("the map's bound moves with the ground and the sea", "[detail][tile]") {
    for (const double dx_m : {12.5, 100.0, 200.0}) {
        for (int level = -1; level >= lm::detail_finest_level(dx_m); --level) {
            CAPTURE(dx_m, level);
            const lm::HeightRange low = lm::map_level_bound({-300.0, -100.0}, dx_m, level, -60.0);
            const lm::HeightRange high = lm::map_level_bound({-240.0, -40.0}, dx_m, level, 0.0);
            CHECK_THAT(low.min_m, WithinAbs(high.min_m - 60.0, 1e-9));
            CHECK_THAT(low.max_m, WithinAbs(high.max_m - 60.0, 1e-9));
        }
    }
}

TEST_CASE("the finer ground is the same with the ground and the sea 60 m lower",
          "[detail][tile]") {
    std::vector<DetailMap> all = shore_maps();
    all.push_back(gorge_map());
    all.push_back(outlet_map());
    all.push_back(mouth_map());
    all.push_back(steep_coast_map());
    all.push_back(wide_river_map());
    // Those of the list that are moved ones themselves.
    std::erase_if(all, [](const DetailMap& map) { return map.fill.sea_level_m != 0.0; });
    REQUIRE(all.size() == 15);
    lm::Xoshiro256ss rng(63);
    for (std::size_t n = 0; n < all.size(); ++n) {
        const DetailMap& map = all[n];
        const DetailMap low = moved(map, -60.0);
        const lm::DetailSource source = map.source();
        const lm::DetailSource low_source = low.source();
        const int finest = lm::detail_finest_level(map.ground.dx());
        // No difference in metres or a slope over 1e-9, and none that is not a number.
        const auto same = [](const lm::TileValues& a, const lm::TileValues& b) {
            const auto close = [](double x, double y) { return std::abs(x - y) <= 1e-9; };
            return close(b.ground_m + 60.0, a.ground_m) && close(b.level_m + 60.0, a.level_m) &&
                   close(b.water_depth_m, a.water_depth_m) && close(b.slope_x, a.slope_x) &&
                   close(b.slope_y, a.slope_y) && a.sand == b.sand && a.gravel == b.gravel;
        };
        for (const int level : {-1, -3, finest}) {
            CAPTURE(n, level);
            std::size_t others = 0;
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::Tile tile = lm::make_tile(source, patch);
                const lm::Tile low_tile = lm::make_tile(low_source, patch);
                for (int row = 0; row <= patch_quads; ++row) {
                    for (int column = 0; column <= patch_quads; ++column) {
                        const lm::TileVertex& a = vertex(tile, column, row);
                        const lm::TileVertex& b = vertex(low_tile, column, row);
                        others += same(a.own, b.own) ? 0u : 1u;
                        // Only every second vertex has a next level's.
                        if (held(patch.x, column, map.ground.nx(), level) % 2 == 0 &&
                            held(patch.y, row, map.ground.ny(), level) % 2 == 0) {
                            others += same(a.next, b.next) ? 0u : 1u;
                        }
                    }
                }
            }
            CHECK(others == 0);
        }
        const lm::MapExtent extent = map.extent();
        std::size_t others_at = 0;
        for (int k = 0; k < 200; ++k) {
            const lm::WorldPoint place = lm::cell_place(extent, random_place(map, rng));
            for (const int level : {0, finest}) {
                const double difference = lm::drawn_level_at(low_source, level, place) + 60.0 -
                                          lm::drawn_level_at(source, level, place);
                others_at += std::abs(difference) <= 1e-9 ? 0u : 1u;
            }
        }
        CAPTURE(n);
        CHECK(others_at == 0);
    }
}

TEST_CASE("the map's bound holds every tile's bound", "[detail][tile]") {
    for (const DetailMap& map : bound_maps()) {
        const auto [low, high] =
            std::minmax_element(map.ground.values().begin(), map.ground.values().end());
        const double dx_m = map.ground.dx();
        for (int level = -1; level >= lm::detail_finest_level(dx_m); --level) {
            const lm::HeightRange of_map = lm::map_level_bound(
                {*low, *high}, dx_m, level, map.fill.sea_level_m);
            for (const lm::PatchId patch : some_patches(map, level)) {
                const lm::HeightRange bound = lm::tile_level_bound(map.source(), patch);
                REQUIRE(of_map.min_m <= bound.min_m);
                REQUIRE(of_map.max_m >= bound.max_m);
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
    for (const DetailMap& map : bound_maps()) {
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

TEST_CASE("the bound of a tile over open deep water is not widened by its depth",
          "[detail][tile]") {
    const DetailMap map = delta_front_map(100.0, 55.0);
    // Cells 0 to 4 and 16 to 20 of a sea that ends at column 7, over a level bed.
    const lm::HeightRange bound = lm::tile_level_bound(map.source(), {-3, 0, 4});
    CHECK(bound.min_m > -65.0);
    CHECK(bound.max_m < 10.0);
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

TEST_CASE("lmcli tile writes the library's bits", "[detail][tile]") {
    const DetailMap map = routed_map(0.0);  // with rock layers, so from a snapshot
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
