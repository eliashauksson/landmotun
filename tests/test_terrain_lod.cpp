#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <numbers>
#include <set>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/field2d.hpp"
#include "core/rng.hpp"
#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "patch_edges.hpp"

using Catch::Matchers::WithinRel;

namespace {

// Drawn heights of the made-up grounds below, metres.
constexpr lm::HeightRange heights{.min_m = 0.0, .max_m = 600.0};
constexpr double dx = 25.0;

lm::MapExtent extent_of(int nx, int ny) {
    return {.nx = nx, .ny = ny, .dx = dx, .origin_x = 1000.0, .origin_y = -500.0};
}

// Grids of one patch and of many, square and not, with last cells that are on a
// coarser level's stride and that are not. The last one is long enough for six levels.
const std::vector<lm::MapExtent> grids = {
    extent_of(2, 2),   extent_of(33, 33),   extent_of(64, 64),     extent_of(65, 70),
    extent_of(130, 3), extent_of(1030, 24), extent_of(1000, 1000), extent_of(9000, 5)};

struct Frame {
    lm::OrbitCamera camera;
    lm::ViewportPx viewport;
};

// Eyes inside and outside the map, on the ground and far above it, for small and
// large pictures.
std::vector<Frame> frames_of(const lm::MapExtent& map) {
    const auto at = [&](double across, double up, double distance_m, double azimuth_deg,
                        double elevation_deg) {
        lm::OrbitCamera camera;
        camera.target = {map.origin_x + across * map.nx * map.dx,
                         map.origin_y + up * map.ny * map.dx, 100.0};
        camera.azimuth_deg = azimuth_deg;
        camera.elevation_deg = elevation_deg;
        camera.distance_m = distance_m;
        return camera;
    };
    const double whole = lm::fit_orbit(map, heights, 0.0, 1.6).distance_m;
    return {{at(0.5, 0.5, 2.0 * dx, 0.0, 5.0), {400, 300}},
            {at(0.1, 0.1, 2.0 * dx, 45.0, 5.0), {160, 75}},
            {at(0.97, 0.4, 300.0 * dx, 90.0, 1.0), {400, 300}},   // outside, low
            {at(0.31, 0.77, 120.0 * dx, 200.0, 89.0), {800, 600}},
            {at(0.0, 1.0, 700.0 * dx, 135.0, 60.0), {400, 300}},  // above the heights
            {at(0.5, 0.5, whole, 0.0, 35.0), {640, 400}},
            {at(0.5, 0.5, 4.0 * whole, 310.0, 35.0), {400, 300}},
            {at(0.6, 0.2, 2.0 * dx, 300.0, 10.0), {3200, 2000}}};
}

lm::LodView view_of(const Frame& frame, const lm::MapExtent& map) {
    return lm::lod_view(frame.camera, map, heights, frame.viewport);
}

// Where a patch's vertex is before it slides.
lm::WorldPoint vertex_place(const lm::MapExtent& map, lm::PatchId patch, int column, int row) {
    return lm::cell_place(
        map, {lm::level_vertex_cell(patch.x * lm::patch_quads + column, map.nx, patch.level),
              lm::level_vertex_cell(patch.y * lm::patch_quads + row, map.ny, patch.level)});
}

struct FineView {
    lm::MapExtent map;
    lm::LodView lod;
};

// The smaller grids and pictures, with floors down to the deepest that 100 m cells use.
std::vector<FineView> fine_views() {
    std::vector<FineView> views;
    for (const lm::MapExtent& map : grids) {
        for (const Frame& frame : frames_of(map)) {
            if (std::max(map.nx, map.ny) > 130 || frame.viewport.height > 600) {
                continue;
            }
            for (const int floor : {0, -1, -3, -7}) {
                views.push_back({map, view_of(frame, map)});
                views.back().lod.floor_level = floor;
            }
        }
    }
    return views;
}

// Ground, water and sediment that differ from cell to cell, with sea and lakes.
struct Ground {
    lm::Field2D<double> z;
    lm::Field2D<double> water;
    lm::Field2D<double> sediment;

    explicit Ground(const lm::MapExtent& map)
        : z(map.nx, map.ny, map.dx, map.origin_x, map.origin_y), water(z), sediment(z) {
        lm::Xoshiro256ss rng(static_cast<std::uint64_t>(map.nx) * 100000u +
                             static_cast<std::uint64_t>(map.ny));
        for (std::size_t k = 0; k < z.size(); ++k) {
            z.values()[k] = -100.0 + 700.0 * rng.uniform01();
            const double kind = rng.uniform01();
            const double depth = 1.0 + 20.0 * rng.uniform01();
            water.values()[k] = z.values()[k] < 0.0 ? lm::water_sea : kind < 0.2 ? depth : 0.0;
            sediment.values()[k] = 1.5 * rng.uniform01();
        }
    }

    lm::PatchVertex vertex(const lm::LodView& view, lm::PatchId patch, int column,
                           int row) const {
        return lm::patch_vertex(z, water, sediment, view, patch, column, row);
    }

    // The vertex of the fixed mesh with this stride, from the rules of core/view3d.hpp.
    lm::PatchVertex mesh_vertex(int column, int row, int stride) const {
        const int i = lm::mesh_vertex_cell(column, z.nx(), stride);
        const int j = lm::mesh_vertex_cell(row, z.ny(), stride);
        const lm::vec3 normal = lm::mesh_normal(z, i, j, stride, 1.0);
        lm::PatchVertex v;
        v.cell = {static_cast<double>(i), static_cast<double>(j)};
        v.elevation_m = z(i, j);
        v.level_m = lm::drawn_level(z(i, j), water(i, j));
        v.water_depth_m = lm::vertex_water_depth(z, water, column, row, stride);
        v.slope_x = -normal.x / normal.z;
        v.slope_y = -normal.y / normal.z;
        v.sand = std::min(sediment(i, j) / lm::sand_full_m, 1.0);
        return v;
    }
};

}  // namespace

TEST_CASE("a level's vertices go from the first cell centre to the last", "[lod]") {
    for (const int n : {1, 2, 33, 64, 65, 130}) {
        for (const int level : {2, 0}) {
            const int count = lm::level_vertices(n, level);
            REQUIRE(count == lm::mesh_vertices(n, 1 << level));
            for (int k = 0; k < count; ++k) {
                CHECK(lm::level_vertex_cell(k, n, level) ==
                      lm::mesh_vertex_cell(k, n, 1 << level));
            }
        }
        for (const int level : {-1, -7}) {
            const int per_cell = 1 << -level;
            const int count = lm::level_vertices(n, level);
            CHECK(count == (n - 1) * per_cell + 1);
            CHECK(lm::level_vertex_cell(0, n, level) == 0.0);
            CHECK(lm::level_vertex_cell(count - 1, n, level) == n - 1);
            CHECK(lm::level_vertex_cell(count + 5, n, level) == n - 1);
            if (n > 1) {
                CHECK(lm::level_vertex_cell(1, n, level) == 1.0 / per_cell);
                CHECK(lm::level_vertex_cell(per_cell, n, level) == 1.0);
            }
        }
    }
}

TEST_CASE("the top level's one node covers the grid") {
    CHECK(lm::top_level(2, 2) == 0);
    CHECK(lm::top_level(64, 64) == 0);
    CHECK(lm::top_level(65, 65) == 0);  // 64 quads
    CHECK(lm::top_level(66, 66) == 1);
    CHECK(lm::top_level(4096, 4096) == 6);
    CHECK(lm::top_level(16384, 16384) == 8);
    CHECK(lm::top_level(4096, 3) == 6);
    CHECK(lm::top_level(3, 4096) == 6);
}

TEST_CASE("the range grows with the viewport and never falls below eight patches") {
    const lm::MapExtent map = extent_of(1000, 1000);
    const lm::OrbitCamera camera = lm::fit_orbit(map, heights, 0.0, 1.6);
    const auto range = [&](int height_px) {
        return lm::lod_view(camera, map, heights, {100, height_px}).range0_m;
    };
    CHECK(range(75) == 256.0 * dx);
    CHECK(range(1) == 256.0 * dx);
    CHECK_THAT(range(8000), WithinRel(2.0 * range(4000), 1e-12));
    // A cell seen face on at the range's end is as many pixels high as asked for.
    const double pixel_m = 2.0 * std::tan(22.5 * std::numbers::pi / 180.0) * range(4000) / 4000.0;
    CHECK_THAT(dx / pixel_m, WithinRel(lm::lod_quad_pixels, 1e-12));
}

TEST_CASE("the LOD distance counts the eye's height only outside the drawn heights") {
    const lm::MapExtent map = extent_of(1000, 1000);
    lm::OrbitCamera camera;
    camera.elevation_deg = 30.0;
    const auto height = [&](double eye_z) {
        camera.distance_m = 400.0;
        camera.target = {3000.0, 2000.0, eye_z - 200.0};
        return lm::lod_view(camera, map, heights, {400, 300}).height_m;
    };
    CHECK_THAT(height(1000.0), WithinRel(400.0, 1e-9));
    CHECK(height(600.0 - 1e-6) == 0.0);
    CHECK(height(300.0) == 0.0);
    CHECK_THAT(height(-50.0), WithinRel(50.0, 1e-9));

    const lm::LodView view{.eye = {100.0, 200.0}, .height_m = 12.0};
    CHECK(lm::lod_distance(view, {103.0, 204.0}) == 13.0);
}

TEST_CASE("the finest level is 0 near the ground and rises with the eye's distance from the map") {
    const lm::MapExtent map = extent_of(1000, 1000);
    const lm::WorldPoint corner{map.origin_x + 0.5 * dx, map.origin_y + 0.5 * dx};
    // The eye's height above the drawn heights, and how far west of the map it is.
    const auto finest = [&](double height_m, double west_m) {
        return lm::finest_level({.eye = {corner.x - west_m, corner.y},
                                 .height_m = height_m,
                                 .range0_m = 1000.0,
                                 .top_level = 4},
                                map);
    };
    for (const bool up : {true, false}) {
        const auto at = [&](double far_m) { return up ? finest(far_m, 0.0) : finest(0.0, far_m); };
        CHECK(at(0.0) == 0);
        CHECK(at(699.0) == 0);
        CHECK(at(701.0) == 1);  // every cell there slides already
        CHECK(at(1399.0) == 1);
        CHECK(at(1401.0) == 2);
        CHECK(at(1e9) == 4);
    }

    // It is that of the finest patch chosen, or the next one if all of that slides.
    std::size_t sliding = 0;
    for (const lm::MapExtent& grid : grids) {
        for (const Frame& frame : frames_of(grid)) {
            CAPTURE(grid.nx, grid.ny, frame.camera.distance_m, frame.viewport.height);
            const lm::LodView view = view_of(frame, grid);
            int lowest = view.top_level;
            double least_slide = 1.0;
            for (const lm::PatchId patch : lm::choose_patches(view, grid)) {
                if (patch.level > lowest) {
                    continue;
                }
                least_slide = patch.level < lowest ? 1.0 : least_slide;
                lowest = patch.level;
                for (int row = 0; row <= lm::patch_quads; ++row) {
                    for (int column = 0; column <= lm::patch_quads; ++column) {
                        const lm::WorldPoint at = vertex_place(grid, patch, column, row);
                        least_slide =
                            std::min(least_slide, lm::slide(view, patch.level,
                                                            lm::lod_distance(view, at)));
                    }
                }
            }
            CHECK(lm::finest_level(view, grid) == lowest + (least_slide > 0.0 ? 1 : 0));
            sliding += least_slide > 0.0 ? 1u : 0u;
        }
    }
    CHECK(sliding > 0);
}

TEST_CASE("the chosen patches cover every cell quad once") {
    std::set<int> levels;
    for (const lm::MapExtent& map : grids) {
        for (const Frame& frame : frames_of(map)) {
            CAPTURE(map.nx, map.ny, frame.camera.distance_m, frame.viewport.height);
            lm::Field2D<int> drawn(map.nx - 1, map.ny - 1, 1.0);
            for (const lm::PatchId patch : lm::choose_patches(view_of(frame, map), map)) {
                levels.insert(patch.level);
                const auto [west, east] = span_of(patch.level, patch.x, map.nx);
                const auto [south, north] = span_of(patch.level, patch.y, map.ny);
                for (int j = static_cast<int>(south); j < north; ++j) {
                    for (int i = static_cast<int>(west); i < east; ++i) {
                        ++drawn(i, j);
                    }
                }
            }
            CHECK(std::ranges::all_of(drawn.values(), [](int n) { return n == 1; }));
        }
    }
    CHECK(levels.size() >= 6);  // so that the cases reach what they are for
}

TEST_CASE("neighbouring patches differ by at most one level") {
    std::size_t steps = 0;
    for (const lm::MapExtent& map : grids) {
        for (const Frame& frame : frames_of(map)) {
            CAPTURE(map.nx, map.ny, frame.camera.distance_m, frame.viewport.height);
            int most = 0;
            for_neighbours(lm::choose_patches(view_of(frame, map), map), map,
                           [&](lm::PatchId a, lm::PatchId b, bool, double, double, double) {
                               most = std::max(most, std::abs(a.level - b.level));
                               steps += a.level != b.level ? 1u : 0u;
                           });
            CHECK(most <= 1);
        }
    }
    CHECK(steps > 100);
}

TEST_CASE("with a floor below level 0 the patches still cover the map once, the nearest first") {
    std::set<int> levels;
    std::size_t steps = 0;
    for (const FineView& view : fine_views()) {
        const lm::MapExtent& map = view.map;
        const int floor = view.lod.floor_level;
        CAPTURE(map.nx, map.ny, view.lod.eye.x, view.lod.eye.y, floor);
        // Counted in patches of the floor level.
        const auto along = [floor](int n) {
            return (lm::level_vertices(n, floor) - 2) / lm::patch_quads + 1;
        };
        lm::Field2D<int> drawn(along(map.nx), along(map.ny), 1.0);
        const auto distance = [&](lm::PatchId patch) {
            const lm::WorldPoint low = vertex_place(map, patch, 0, 0);
            const lm::WorldPoint high = vertex_place(map, patch, lm::patch_quads, lm::patch_quads);
            return lm::lod_distance(view.lod, {std::clamp(view.lod.eye.x, low.x, high.x),
                                               std::clamp(view.lod.eye.y, low.y, high.y)});
        };
        const std::vector<lm::PatchId> patches = lm::choose_patches(view.lod, map);
        double nearest = distance(patches.front());
        for (const lm::PatchId patch : patches) {
            REQUIRE(patch.level >= floor);
            levels.insert(patch.level);
            nearest = std::min(nearest, distance(patch));
            const int side = 1 << (patch.level - floor);
            for (int y = patch.y * side; y < std::min((patch.y + 1) * side, drawn.ny()); ++y) {
                for (int x = patch.x * side; x < std::min((patch.x + 1) * side, drawn.nx()); ++x) {
                    ++drawn(x, y);
                }
            }
        }
        CHECK(std::ranges::all_of(drawn.values(), [](int n) { return n == 1; }));
        CHECK(distance(patches.front()) == nearest);
        int most = 0;
        for_neighbours(patches, map,
                       [&](lm::PatchId a, lm::PatchId b, bool, double, double, double) {
                           most = std::max(most, std::abs(a.level - b.level));
                           steps += a.level != b.level ? 1u : 0u;
                       });
        CHECK(most <= 1);
    }
    CHECK(levels.contains(-7));
    CHECK(levels.contains(0));
    CHECK(steps > 100);
}

TEST_CASE("below level 0 the range halves with every level, down to the floor") {
    const lm::MapExtent map = extent_of(1000, 1000);
    const lm::WorldPoint corner = lm::cell_place(map, {0.0, 0.0});
    const auto finest = [&](double height_m, int floor_level) {
        return lm::finest_level({.eye = corner,
                                 .height_m = height_m,
                                 .range0_m = 1024.0,
                                 .top_level = 4,
                                 .floor_level = floor_level},
                                map);
    };
    CHECK(finest(0.0, -7) == -7);
    CHECK(finest(5.5, -7) == -7);  // the range is 8 m, and 70 % of it 5.6
    CHECK(finest(5.7, -7) == -6);
    CHECK(finest(0.0, -2) == -2);
    CHECK(finest(720.0, -7) == 1);
    const lm::LodView view{
        .eye = {}, .range0_m = 1024.0, .top_level = 4, .floor_level = -3};
    CHECK(lm::slide(view, -3, 128.0) == 1.0);
    CHECK_THAT(lm::slide(view, -3, 128.0 * 0.825), WithinRel(0.5, 1e-9));
    CHECK(lm::slide(view, -3, 89.0) == 0.0);
}

TEST_CASE("a wider view keeps more patches") {
    const lm::MapExtent map = extent_of(300, 200);
    lm::OrbitCamera camera;
    camera.target = {map.origin_x + 150.0 * dx, map.origin_y + 100.0 * dx, 300.0};
    camera.elevation_deg = 40.0;
    camera.distance_m = 60.0 * dx;
    const lm::vec3 anchor =
        lm::anchor_position(map, lm::anchor_cell(map, {camera.target.x, camera.target.y}));
    const auto kept = [&](double azimuth_deg, double widening) {
        lm::OrbitCamera turned = camera;
        turned.azimuth_deg = azimuth_deg;
        const lm::mat4 matrix = lm::view_projection(turned, 4.0 / 3.0, anchor);
        std::set<std::pair<int, int>> patches;
        for (int y = 0; y < 7; ++y) {
            for (int x = 0; x < 10; ++x) {
                if (lm::patch_in_view({0, x, y}, map, heights, matrix, anchor, widening)) {
                    patches.insert({x, y});
                }
            }
        }
        return patches;
    };
    const auto wide = kept(30.0, 1.25);
    CHECK(wide.size() > kept(30.0, 1.0).size());
    // So that a short turn needs nothing new.
    for (const double azimuth_deg : {28.0, 30.0, 32.0}) {
        CHECK(std::ranges::includes(wide, kept(azimuth_deg, 1.0)));
    }
}

// The no-crack test: both sides draw the same points in the same order, so no vertex
// of one lies inside a segment of the other, and they look the same there.
TEST_CASE("patches that share an edge give the same vertices there") {
    std::size_t between_levels = 0;
    std::size_t sliding = 0;
    for (const lm::MapExtent& map : grids) {
        const Ground ground(map);
        for (const Frame& frame : frames_of(map)) {
            CAPTURE(map.nx, map.ny, frame.camera.distance_m, frame.viewport.height);
            const lm::LodView view = view_of(frame, map);
            const auto vertex = [&](lm::PatchId patch, int column, int row) {
                return ground.vertex(view, patch, column, row);
            };
            std::size_t unequal = 0;
            for_neighbours(
                lm::choose_patches(view, map), map,
                [&](lm::PatchId a, lm::PatchId b, bool vertical, double at, double first,
                    double last) {
                    const auto on_a = side_vertices(vertex, map, a, vertical, at, first, last);
                    const auto on_b = side_vertices(vertex, map, b, vertical, at, first, last);
                    unequal += std::ranges::equal(on_a, on_b, same_vertex) ? 0u : 1u;
                    for (const lm::PatchVertex& v : on_a) {
                        // On the shared line still.
                        unequal += (vertical ? v.cell.x : v.cell.y) == at ? 0u : 1u;
                        sliding += v.slide > 0.0 && v.slide < 1.0 ? 1u : 0u;
                    }
                    between_levels += a.level != b.level ? 1u : 0u;
                });
            CHECK(unequal == 0);
        }
    }
    CHECK(between_levels > 100);
    CHECK(sliding > 1000);
}

TEST_CASE("level 0 without a slide is the mesh at stride 1") {
    const lm::MapExtent map = extent_of(65, 70);
    const Ground ground(map);
    const lm::LodView view{.eye = lm::map_centre(map), .range0_m = 256.0 * dx, .top_level = 1};
    for (const lm::PatchId patch : lm::choose_patches(view, map)) {
        REQUIRE(patch.level == 0);
        bool same = true;
        for (int row = 0; row <= lm::patch_quads; ++row) {
            for (int column = 0; column <= lm::patch_quads; ++column) {
                const lm::PatchVertex v = ground.vertex(view, patch, column, row);
                const int i = std::min(patch.x * lm::patch_quads + column, map.nx - 1);
                const int j = std::min(patch.y * lm::patch_quads + row, map.ny - 1);
                same = same && v.slide == 0.0 && same_vertex(v, ground.mesh_vertex(i, j, 1));
            }
        }
        CHECK(same);
    }
}

TEST_CASE("a fully slid patch is the next level's mesh") {
    for (const lm::MapExtent& map : {extent_of(65, 70), extent_of(1030, 24), extent_of(131, 6)}) {
        const Ground ground(map);
        for (int level = 0; level < 3; ++level) {
            const int stride = 1 << level;
            // So high that all ground is past the end of this level's range.
            const lm::LodView view{.eye = lm::map_centre(map),
                                   .height_m = stride * 1000.0,
                                   .range0_m = 1000.0,
                                   .top_level = 9};
            const int last_i = lm::mesh_vertices(map.nx, stride) - 1;
            const int last_j = lm::mesh_vertices(map.ny, stride) - 1;
            const int parent_last_i = lm::mesh_vertices(map.nx, 2 * stride) - 1;
            const int parent_last_j = lm::mesh_vertices(map.ny, 2 * stride) - 1;
            bool same = true;
            for (int y = 0; y * lm::patch_quads < last_j; ++y) {
                for (int x = 0; x * lm::patch_quads < last_i; ++x) {
                    for (int row = 0; row <= lm::patch_quads; ++row) {
                        for (int column = 0; column <= lm::patch_quads; ++column) {
                            const int k = x * lm::patch_quads + column;
                            const int l = y * lm::patch_quads + row;
                            const lm::PatchVertex v =
                                ground.vertex(view, {level, x, y}, column, row);
                            same = same && v.slide == 1.0 &&
                                   same_vertex(v, ground.mesh_vertex(
                                                      k >= last_i ? parent_last_i : k / 2,
                                                      l >= last_j ? parent_last_j : l / 2,
                                                      2 * stride));
                        }
                    }
                }
            }
            CAPTURE(map.nx, map.ny, level);
            CHECK(same);
        }
    }
}

TEST_CASE("the last cell never slides, and no vertex leaves its patch") {
    for (const lm::MapExtent& map : grids) {
        const Ground ground(map);
        for (const Frame& frame : frames_of(map)) {
            CAPTURE(map.nx, map.ny, frame.camera.distance_m, frame.viewport.height);
            const lm::LodView view = view_of(frame, map);
            bool inside = true;
            bool last_stays = true;
            for (const lm::PatchId patch : lm::choose_patches(view, map)) {
                const auto [west, east] = span_of(patch.level, patch.x, map.nx);
                const auto [south, north] = span_of(patch.level, patch.y, map.ny);
                // A row and a column of it: the axes slide alike.
                for (int k = 0; k <= lm::patch_quads; ++k) {
                    for (const lm::PatchVertex& v :
                         {ground.vertex(view, patch, k, 7), ground.vertex(view, patch, 7, k)}) {
                        inside = inside && v.cell.x >= west && v.cell.x <= east &&
                                 v.cell.y >= south && v.cell.y <= north;
                    }
                }
                // The outermost vertices of a patch that ends at the last cell.
                const lm::PatchVertex corner =
                    ground.vertex(view, patch, lm::patch_quads, lm::patch_quads);
                last_stays = last_stays && corner.cell.x == east && corner.cell.y == north;
            }
            CHECK(inside);
            CHECK(last_stays);
        }
    }
}

TEST_CASE("the slide runs from 0 at 70 % of the range to 1 at 95 %, and the top level never slides") {
    const lm::LodView view{.eye = {}, .height_m = 0.0, .range0_m = 1000.0, .top_level = 3};
    CHECK(lm::slide(view, 0, 0.0) == 0.0);
    CHECK(lm::slide(view, 0, 699.0) == 0.0);
    CHECK_THAT(lm::slide(view, 0, 825.0), WithinRel(0.5, 1e-9));
    CHECK(lm::slide(view, 0, 951.0) == 1.0);
    CHECK(lm::slide(view, 0, 1e9) == 1.0);
    CHECK(lm::slide(view, 2, 2799.0) == 0.0);
    CHECK_THAT(lm::slide(view, 2, 3300.0), WithinRel(0.5, 1e-9));
    CHECK(lm::slide(view, 2, 3801.0) == 1.0);
    CHECK(lm::slide(view, 3, 1e9) == 0.0);
}

TEST_CASE("a culled patch has every vertex outside one clip plane") {
    constexpr double exaggeration = 2.0;
    const lm::MapExtent map = extent_of(300, 200);
    const Ground ground(map);
    const lm::HeightRange drawn = lm::shown_heights({-100.0, 625.0}, exaggeration);
    lm::Xoshiro256ss rng(5);
    std::size_t culled = 0;
    std::size_t kept = 0;
    std::size_t wrong = 0;
    for (int n = 0; n < 20; ++n) {
        lm::OrbitCamera camera;
        camera.target = {map.origin_x + rng.uniform01() * map.nx * dx,
                         map.origin_y + rng.uniform01() * map.ny * dx, 400.0 * rng.uniform01()};
        camera.azimuth_deg = 360.0 * rng.uniform01();
        camera.elevation_deg = 1.0 + 88.0 * rng.uniform01();
        camera.distance_m = 2.0 * dx * std::pow(200.0, rng.uniform01());
        const lm::ViewportPx viewport{400, 300};
        const lm::vec3 anchor = lm::anchor_position(
            map, lm::anchor_cell(map, {camera.target.x, camera.target.y}));
        const lm::mat4 matrix = lm::view_projection(camera, 4.0 / 3.0, anchor);
        const lm::LodView view = lm::lod_view(camera, map, drawn, viewport);
        for (const lm::PatchId patch : lm::choose_patches(view, map)) {
            if (lm::patch_in_view(patch, map, drawn, matrix, anchor)) {
                ++kept;
                continue;
            }
            ++culled;
            bool left = true, right = true, below = true, above = true, nearer = true;
            for (int row = 0; row <= lm::patch_quads; ++row) {
                for (int column = 0; column <= lm::patch_quads; ++column) {
                    const lm::PatchVertex v = ground.vertex(view, patch, column, row);
                    const lm::vec4 clip =
                        matrix * lm::vec4{map.origin_x + (v.cell.x + 0.5) * dx - anchor.x,
                                          map.origin_y + (v.cell.y + 0.5) * dx - anchor.y,
                                          v.level_m * exaggeration, 1.0};
                    left = left && clip.x < -clip.w;
                    right = right && clip.x > clip.w;
                    below = below && clip.y < -clip.w;
                    above = above && clip.y > clip.w;
                    nearer = nearer && clip.z > clip.w;
                }
            }
            wrong += left || right || below || above || nearer ? 0u : 1u;
        }
    }
    CHECK(wrong == 0);
    CHECK(culled > 100);
    CHECK(kept > 100);
}

TEST_CASE("the first patch chosen is the nearest") {
    for (const lm::MapExtent& map : grids) {
        for (const Frame& frame : frames_of(map)) {
            CAPTURE(map.nx, map.ny, frame.camera.distance_m, frame.viewport.height);
            const lm::LodView view = view_of(frame, map);
            const auto distance = [&](lm::PatchId patch) {
                const lm::WorldPoint low = vertex_place(map, patch, 0, 0);
                const lm::WorldPoint high = vertex_place(map, patch, lm::patch_quads, lm::patch_quads);
                return lm::lod_distance(view, {std::clamp(view.eye.x, low.x, high.x),
                                               std::clamp(view.eye.y, low.y, high.y)});
            };
            const std::vector<lm::PatchId> patches = lm::choose_patches(view, map);
            const auto nearest = std::ranges::min_element(patches, {}, distance);
            CHECK(distance(patches.front()) == distance(*nearest));
        }
    }
}

TEST_CASE("the patch count at 4096 x 4096 stays bounded") {
    // Cameras of `landmotun --frame-times`, on flat ground in the middle of the heights.
    const lm::MapExtent map{.nx = 4096, .ny = 4096, .dx = 100.0};
    const lm::HeightRange drawn{.min_m = 0.0, .max_m = 3000.0};
    const lm::ViewportPx viewport{1920, 1200};
    constexpr double aspect = 1.6;
    const double ground = 1500.0;
    const auto closest = [&](double across, double azimuth_deg) {
        lm::OrbitCamera camera;
        camera.target = {across * map.nx * map.dx, across * map.ny * map.dx, ground};
        camera.azimuth_deg = azimuth_deg;
        camera.elevation_deg = 5.0;
        camera.distance_m = lm::orbit_limits(map, drawn, aspect).min_distance_m;
        return camera;
    };
    struct Counted {
        lm::OrbitCamera camera;
        std::size_t most_chosen;
        std::size_t most_drawn;
    };
    // A quarter above what was found with lod_quad_pixels = 2.
    for (const Counted& pose : {Counted{lm::fit_orbit(map, drawn, ground, aspect), 80, 80},
                                Counted{closest(0.5, 0.0), 4650, 920},
                                Counted{closest(0.1, 45.0), 2740, 1230}}) {
        const lm::LodView view = lm::lod_view(pose.camera, map, drawn, viewport);
        const std::vector<lm::PatchId> patches = lm::choose_patches(view, map);
        const lm::vec3 anchor = lm::anchor_position(
            map, lm::anchor_cell(map, {pose.camera.target.x, pose.camera.target.y}));
        const lm::mat4 matrix = lm::view_projection(pose.camera, aspect, anchor);
        const auto drawn_count = std::ranges::count_if(patches, [&](lm::PatchId patch) {
            return lm::patch_in_view(patch, map, drawn, matrix, anchor);
        });
        CAPTURE(pose.camera.distance_m, pose.camera.target.x);
        CHECK(patches.size() <= pose.most_chosen);
        CHECK(drawn_count > 0);
        CHECK(static_cast<std::size_t>(drawn_count) <= pose.most_drawn);
    }
}
