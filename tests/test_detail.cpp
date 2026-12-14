#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail_maps.hpp"

using Catch::Matchers::WithinAbs;

namespace {

// The surface of one level over the whole of cell (i, j) and its neighbours' borders.
lm::DetailGround over_cell(const DetailMap& map, int level, int i, int j) {
    return {map.source(), level, {i - 0.5, j - 0.5}, {i + 0.5, j + 0.5}};
}

// The mean of value(u, v) over cell (i, j), by 4-point Gauss-Legendre along each axis
// of `pieces` x `pieces` parts: exact for polynomials up to degree 7 along an axis,
// which the surface is on each lattice cell of its finest octave (degree 6).
template <typename Value>
double mean_over_cell(int i, int j, int pieces, Value value) {
    constexpr std::array<double, 4> nodes = {-0.86113631159405258, -0.33998104358485626,
                                             0.33998104358485626, 0.86113631159405258};
    constexpr std::array<double, 4> weights = {0.34785484513745386, 0.65214515486254614,
                                               0.65214515486254614, 0.34785484513745386};
    const double half = 0.5 / pieces;
    double sum = 0.0;
    for (int b = 0; b < pieces; ++b) {
        for (int a = 0; a < pieces; ++a) {
            for (std::size_t q = 0; q < 4; ++q) {
                for (std::size_t p = 0; p < 4; ++p) {
                    const double u = i - 0.5 + (2 * a + 1 + nodes[p]) * half;
                    const double v = j - 0.5 + (2 * b + 1 + nodes[q]) * half;
                    sum += weights[p] * weights[q] * value(u, v);
                }
            }
        }
    }
    return sum / (4.0 * pieces * pieces);
}

// The lattice cells along a cell of the finest octave of a level; 2 without octaves,
// since the curved pieces meet the cells' mesh in quarters of a cell.
int pieces_of(int level) { return level < -1 ? 1 << (-level - 1) : 2; }

const std::vector<lm::CellIndex> nine_cells = {{0, 0},  {1, 12}, {5, 5},   {7, 19}, {12, 0},
                                               {12, 12}, {17, 3}, {20, 21}, {23, 23}};

// Every point of a fine lattice over part of a map, some of them on cell borders.
template <typename Check>
void for_points(int nx, int ny, double step, Check check) {
    for (double v = 0.0; v <= ny - 1; v += step) {
        for (double u = 0.0; u <= nx - 1; u += step) {
            check(u, v);
        }
    }
}

}  // namespace

TEST_CASE("the finest level has vertices a metre apart or less", "[detail]") {
    CHECK(lm::detail_finest_level(100.0) == -7);
    CHECK(lm::detail_finest_level(50.0) == -6);
    CHECK(lm::detail_finest_level(12.2) == -4);
    CHECK(lm::detail_finest_level(1.0) == 0);
    CHECK(lm::detail_finest_level(0.5) == 0);
    CHECK(lm::detail_finest_level(1e6) == -14);
}

TEST_CASE("the cells' mesh is level 0's vertices with straight triangles between",
          "[detail]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    lm::Field2D<double> water = map.ground;
    for (std::size_t k = 0; k < water.size(); ++k) {
        water.values()[k] = lm::drawn_water(map.fill.lake_depth.values()[k],
                                            map.fill.sea.values()[k] != 0);
    }
    const lm::LodView still{};  // top level 0, so nothing slides
    const lm::DetailGround surface(source, -1, {0, 0}, {23, 23});
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 24; ++i) {
            const lm::PatchVertex want =
                lm::patch_vertex(map.ground, water, map.world.sediment, still, {0, 0, 0}, i, j);
            const lm::GroundPoint got = surface.cells_mesh(i, j);
            const lm::vec2 slopes = surface.cells_slopes(i, j);
            REQUIRE(got.ground_m == want.elevation_m);
            REQUIRE(got.level_m == want.level_m);
            REQUIRE(got.water_depth_m == want.water_depth_m);
            REQUIRE(got.sand == want.sand);
            REQUIRE(slopes.x == want.slope_x);
            REQUIRE(slopes.y == want.slope_y);
        }
    }
    // On each side of the north-west to south-east diagonal, the plane of the corners.
    const auto z = [&map](int i, int j) { return map.ground(i, j); };
    for (int j = 0; j < 23; ++j) {
        for (int i = 0; i < 23; ++i) {
            const double low = surface.cells_mesh(i + 0.25, j + 0.5).ground_m;
            const double high = surface.cells_mesh(i + 0.75, j + 0.5).ground_m;
            REQUIRE_THAT(low, WithinAbs(0.25 * z(i, j) + 0.25 * z(i + 1, j) + 0.5 * z(i, j + 1),
                                        1e-10));
            REQUIRE_THAT(high, WithinAbs(0.25 * z(i + 1, j + 1) + 0.25 * z(i, j + 1) +
                                             0.5 * z(i + 1, j),
                                         1e-10));
        }
    }
    CHECK(lm::cells_point(source, 3.25, 4.5).ground_m ==
          surface.cells_mesh(3.25, 4.5).ground_m);
}

TEST_CASE("a curved piece has its cell's height as mean, and no step or crease at a border",
          "[detail]") {
    const DetailMap map = rough_map(24, 24, 100.0);
    const lm::DetailGround all(map.source(), -1, {-0.5, -0.5}, {23.5, 23.5});
    // The slope per cell at distance 0 from five heights h apart, exact for a quartic.
    constexpr double h = 0.125;
    const auto slope_from = [](auto height) {
        return (-25.0 * height(0.0) + 48.0 * height(h) - 36.0 * height(2.0 * h) +
                16.0 * height(3.0 * h) - 3.0 * height(4.0 * h)) /
               (12.0 * h);
    };
    // Along a line across a border at 0: the far side owns the border itself.
    const auto check_border = [&](auto height) {
        constexpr double near_side = -1e-13;
        REQUIRE_THAT(height(near_side), WithinAbs(height(0.0), 1e-9));
        const double ahead = slope_from([&](double t) { return height(t); });
        const double behind =
            -slope_from([&](double t) { return height(t == 0.0 ? near_side : -t); });
        REQUIRE_THAT(ahead, WithinAbs(behind, 1e-8));
    };
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 24; ++i) {
            const double mean = mean_over_cell(
                i, j, 1, [&](double u, double v) { return all.curved_piece(u, v); });
            REQUIRE_THAT(mean, WithinAbs(map.ground(i, j), 1e-9));
            // The map's own far borders have no other side.
            for (const double along : {-0.5, -0.2, 0.0, 0.37}) {
                if (i < 23) {
                    check_border(
                        [&](double t) { return all.curved_piece(i + 0.5 + t, j + along); });
                }
                if (j < 23) {
                    check_border(
                        [&](double t) { return all.curved_piece(i + along, j + 0.5 + t); });
                }
            }
        }
    }
}

TEST_CASE("curved pieces reproduce a plane away from the edge", "[detail]") {
    lm::Field2D<double> plane(12, 10, 50.0);
    for (int j = 0; j < 10; ++j) {
        for (int i = 0; i < 12; ++i) {
            plane(i, j) = 100.0 + 3.0 * i - 7.0 * j;
        }
    }
    const DetailMap map = dry_map(plane);
    const lm::DetailGround surface(map.source(), -1, {2, 2}, {9, 7});
    for (double v = 2.0; v <= 7.0; v += 0.125) {
        for (double u = 2.0; u <= 9.0; u += 0.125) {
            REQUIRE_THAT(surface.curved_piece(u, v), WithinAbs(100.0 + 3.0 * u - 7.0 * v, 1e-10));
        }
    }
}

TEST_CASE("a curved piece stays near the heights around it", "[detail]") {
    lm::Field2D<double> board(16, 16, 10.0);
    lm::Field2D<double> spike(16, 16, 10.0);
    // The signs of the 25 weights at a cell's centre, which reach the bound there.
    lm::Field2D<double> worst(16, 16, 10.0);
    const auto sign = [](int d) { return d == 1 || d == -1 ? -1 : 1; };
    for (int j = 0; j < 16; ++j) {
        for (int i = 0; i < 16; ++i) {
            board(i, j) = (i + j) % 2 == 0 ? 40.0 : -40.0;
            worst(i, j) = sign(i - 8) * sign(j - 8) > 0 ? 40.0 : -40.0;
        }
    }
    spike(8, 8) = 500.0;
    double widest = 0.0;
    for (const DetailMap& map : {rough_map(16, 16, 100.0), dry_map(board), dry_map(spike),
                                 dry_map(worst)}) {
        const lm::DetailGround surface(map.source(), -1, {0, 0}, {15, 15});
        for_points(16, 16, 0.125, [&](double u, double v) {
            const int i = static_cast<int>(std::floor(u + 0.5));
            const int j = static_cast<int>(std::floor(v + 0.5));
            double low = std::numeric_limits<double>::infinity();
            double high = -low;
            for (int nj = std::max(j - 2, 0); nj <= std::min(j + 2, 15); ++nj) {
                for (int ni = std::max(i - 2, 0); ni <= std::min(i + 2, 15); ++ni) {
                    low = std::min(low, map.ground(ni, nj));
                    high = std::max(high, map.ground(ni, nj));
                }
            }
            const double b = surface.curved_piece(u, v);
            const double over = std::max(b - high, low - b);
            REQUIRE(over <= lm::curved_widening * (high - low) + 1e-9);
            if (high > low) {
                widest = std::max(widest, over / (high - low));
            }
        });
    }
    CHECK_THAT(widest, WithinAbs(lm::curved_widening, 1e-12));  // and the bound is reached
}

TEST_CASE("roughness follows the rock, the sediment and the slope", "[detail]") {
    const auto slope_map = [](double slope, double sediment_m, double hard_fraction) {
        lm::Field2D<double> ground(8, 8, 10.0);
        for (int j = 0; j < 8; ++j) {
            for (int i = 0; i < 8; ++i) {
                ground(i, j) = 100.0 + slope * ground.cell_x(i);
            }
        }
        DetailMap map = dry_map(ground);
        map.world.sediment.fill(sediment_m);
        map.world.geology =
            lm::make_geology(ground, 1,
                             {.layer_thickness_m = 10.0,
                              .hard_fraction = hard_fraction,
                              .hard_k_factor = 0.5,
                              .dip_deg = 0.0,
                              .dip_direction_deg = 0.0,
                              .fold_amplitude_m = 0.0,
                              .fold_wavelength_m = 1000.0});
        return lm::DetailGround(map.source(), -1, {3, 3}, {4, 4}).roughness(3.3, 3.8);
    };
    CHECK_THAT(slope_map(1.0, 0.0, 1.0), WithinAbs(lm::rough_hard, 1e-12));
    CHECK_THAT(slope_map(1.0, 0.0, 0.0), WithinAbs(lm::rough_soft, 1e-12));
    CHECK_THAT(slope_map(1.0, 2.0, 1.0), WithinAbs(lm::rough_sediment, 1e-12));
    CHECK_THAT(slope_map(1.0, 0.5, 1.0),
               WithinAbs(0.5 * (lm::rough_hard + lm::rough_sediment), 1e-12));
    CHECK_THAT(slope_map(0.0, 0.0, 0.0), WithinAbs(0.3 * lm::rough_soft, 1e-12));
    CHECK_THAT(slope_map(0.25, 0.0, 0.0), WithinAbs(0.65 * lm::rough_soft, 1e-12));
}

TEST_CASE("an octave is 0 at the coarser level's vertices and within its bound", "[detail]") {
    const DetailMap map = rough_map(24, 24, 100.0);
    const lm::DetailGround surface(map.source(), -7, {4, 4}, {7, 7});
    for (int octave = -2; octave >= -7; --octave) {
        const double coarser = std::ldexp(1.0, octave + 1);
        for (double v = 4.0; v <= 7.0; v += std::max(coarser, 0.0625)) {
            for (double u = 4.0; u <= 7.0; u += coarser) {
                REQUIRE(surface.octave(octave, u, v) == 0.0);
            }
        }
        const double bound = lm::detail_octave_bound(100.0, octave);
        double largest = 0.0;
        for (int k = 0; k < 20000; ++k) {
            const double value =
                surface.octave(octave, 4.0 + 0.0149 * (k % 200), 4.0 + 0.0299 * (k / 200));
            largest = std::max(largest, std::abs(value));
        }
        CHECK(largest <= bound);
        CHECK(largest > 0.1 * bound);
    }
}

TEST_CASE("every octave has a mean of 0 over every cell", "[detail]") {
    const DetailMap rough = rough_map(24, 24, 100.0);
    const auto check = [](const DetailMap& map, int level, int i, int j) {
        const lm::DetailGround surface = over_cell(map, level, i, j);
        for (int octave = -2; octave >= level; --octave) {
            const double mean = mean_over_cell(i, j, pieces_of(octave), [&](double u, double v) {
                return surface.octave(octave, u, v);
            });
            const double wavelength = map.ground.dx() / pieces_of(octave);
            REQUIRE(std::abs(mean) <= 1e-12 * wavelength);
        }
    };
    for (const lm::CellIndex at : nine_cells) {
        check(rough, -7, at.i, at.j);
    }
    // Where the roughness falls to 0 near water it varies most.
    const DetailMap wet = wet_map(24, 24, 100.0);
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 24; ++i) {
            check(wet, -4, i, j);
        }
    }
}

TEST_CASE("the surface keeps the mean of every cell away from water", "[detail]") {
    const auto check = [](const DetailMap& map, int level, int i, int j) {
        const lm::DetailGround surface = over_cell(map, level, i, j);
        const double mean = mean_over_cell(i, j, pieces_of(level), [&](double u, double v) {
            return surface.at(u, v).ground_m;
        });
        REQUIRE_THAT(mean, WithinAbs(map.ground(i, j), 1e-9));
    };
    const DetailMap fine = rough_map(24, 24, 12.5);
    for (int level = -1; level >= lm::detail_finest_level(12.5); --level) {
        for (int j = 0; j < 24; ++j) {
            for (int i = 0; i < 24; ++i) {
                check(fine, level, i, j);
            }
        }
    }
    const DetailMap rough = rough_map(24, 24, 100.0);
    for (int level = -1; level >= lm::detail_finest_level(100.0); --level) {
        for (const lm::CellIndex at : nine_cells) {
            check(rough, level, at.i, at.j);
        }
    }
}

TEST_CASE("the surface keeps the means of a simulated map", "[detail]") {
    for (const double years : {0.0, 10000.0}) {
        const DetailMap map = check_map(years);
        int checked = 0;
        int near_water = 0;
        for (int j = 0; j < 64; j += 5) {
            for (int i = 0; i < 64; i += 5) {
                if (map.wet_within(i, j, 2)) {
                    ++near_water;
                    continue;
                }
                ++checked;
                for (int level = -1; level >= -4; --level) {
                    const lm::DetailGround surface = over_cell(map, level, i, j);
                    const double mean =
                        mean_over_cell(i, j, pieces_of(level), [&](double u, double v) {
                            return surface.at(u, v).ground_m;
                        });
                    REQUIRE_THAT(mean, WithinAbs(map.ground(i, j), 1e-9));
                }
            }
        }
        CHECK(checked > 20);
        CHECK(near_water > 20);
    }
}

TEST_CASE("a finer level is the coarser one plus one octave", "[detail]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailGround finest(source, -7, {0, 0}, {14, 14});
    for (int level = -2; level >= -7; --level) {
        const lm::DetailGround fine(source, level, {0, 0}, {14, 14});
        const lm::DetailGround coarse(source, level + 1, {0, 0}, {14, 14});
        for (double v = 0.0; v <= 14.0; v += 0.71) {
            for (double u = 0.0; u <= 14.0; u += 0.37) {
                const lm::GroundPoint a = fine.at(u, v);
                const lm::GroundPoint b = coarse.at(u, v);
                REQUIRE_THAT(a.ground_m - b.ground_m,
                             WithinAbs(finest.octave(level, u, v), 1e-12));
                REQUIRE_THAT(a.level_m - b.level_m,
                             WithinAbs(finest.octave(level, u, v), 1e-12));
                REQUIRE(a.water_depth_m == b.water_depth_m);
                REQUIRE(a.sand == b.sand);
            }
        }
    }
}

TEST_CASE("beside water the surface is the cells' mesh", "[detail]") {
    for (const DetailMap& map : {wet_map(24, 24, 100.0), check_map(10000.0)}) {
        const int nx = map.ground.nx();
        const int ny = map.ground.ny();
        const lm::DetailGround surface(map.source(), -4, {0, 0}, {nx - 1.0, ny - 1.0});
        int wet_points = 0;
        int lifted = 0;
        for_points(nx, ny, 0.1875, [&](double u, double v) {
            const int i = static_cast<int>(std::floor(u));
            const int j = static_cast<int>(std::floor(v));
            const lm::GroundPoint cells = surface.cells_mesh(u, v);
            const lm::GroundPoint point = surface.at(u, v);
            bool wet_corner = false;
            for (int dj = 0; dj <= 1; ++dj) {
                for (int di = 0; di <= 1; ++di) {
                    wet_corner = wet_corner ||
                                 map.wet_within(std::min(i + di, nx - 1), std::min(j + dj, ny - 1), 0);
                }
            }
            if (wet_corner) {
                ++wet_points;
                REQUIRE(surface.roughness(u, v) == 0.0);
                REQUIRE(surface.dryness(u, v) == 0.0);
                REQUIRE(point.ground_m == cells.ground_m);
                REQUIRE(point.level_m == cells.level_m);
            } else {
                lifted += point.ground_m != cells.ground_m ? 1 : 0;
                // Dry ground is drawn where it is.
                REQUIRE(point.level_m == point.ground_m);
            }
            REQUIRE(point.water_depth_m == cells.water_depth_m);
            REQUIRE(point.sand == cells.sand);
        });
        CHECK(wet_points > 100);
        CHECK(lifted > 1000);
    }
    // In the middle of the 3 x 3 lake, the level is the lake's.
    const DetailMap map = wet_map(24, 24, 100.0);
    CHECK_THAT(lm::detail_point(map.source(), -6, 12.3, 11.2).level_m, WithinAbs(30.0, 1e-12));
    CHECK(lm::detail_point(map.source(), -6, 12.3, 11.2).water_depth_m > 2.0);
    // The lake too shallow to be drawn has detail on it as any ground.
    CHECK(lm::DetailGround(map.source(), -3, {18, 5}, {18, 5}).dryness(18.0, 5.0) == 1.0);
}

TEST_CASE("a point has the same bits whatever box it is asked in", "[detail]") {
    for (const DetailMap& map : {wet_map(24, 24, 100.0), rough_map(2, 2, 100.0),
                                 rough_map(65, 70, 30.0), rough_map(130, 3, 100.0)}) {
        const lm::DetailSource source = map.source();
        const double u_end = map.ground.nx() - 1.0;
        const double v_end = map.ground.ny() - 1.0;
        const lm::DetailGround all(source, -5, {0, 0}, {u_end, v_end});
        lm::Xoshiro256ss rng(9);
        for (int k = 0; k < 400; ++k) {
            // Some on vertices, the last row and column included.
            const double grid = k % 2 == 0 ? 0x1p-5 : 0x1p-30;
            const double u = std::min(std::ceil(rng.uniform01() * u_end / grid) * grid, u_end);
            const double v = std::min(std::ceil(rng.uniform01() * v_end / grid) * grid, v_end);
            const lm::GroundPoint a = lm::detail_point(source, -5, u, v);
            const lm::GroundPoint b = all.at(u, v);
            REQUIRE(a.ground_m == b.ground_m);
            REQUIRE(a.level_m == b.level_m);
            REQUIRE(a.water_depth_m == b.water_depth_m);
            REQUIRE(a.sand == b.sand);
        }
    }
}

TEST_CASE("detail follows the seed, and bad arguments are refused", "[detail]") {
    DetailMap map = rough_map(8, 8, 100.0);
    const lm::DetailSource source = map.source();
    lm::DetailSource other = source;
    other.seed += 1;
    CHECK(lm::detail_point(source, -4, 3.3, 3.3).ground_m ==
          lm::detail_point(map.source(), -4, 3.3, 3.3).ground_m);
    CHECK(lm::detail_point(source, -4, 3.3, 3.3).ground_m !=
          lm::detail_point(other, -4, 3.3, 3.3).ground_m);
    CHECK_THROWS_AS(lm::detail_point(source, 0, 3.0, 3.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::detail_point(source, -15, 3.0, 3.0), std::invalid_argument);
    map.fill.sea = lm::Field2D<std::uint8_t>(7, 8, 100.0);
    CHECK_THROWS_AS(map.source(), std::invalid_argument);
}
