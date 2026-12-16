#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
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

// The lattice cells along a cell of the finest octave of a level; 1 without octaves.
int pieces_of(int level) { return 1 << (-level - 1); }

// Requires the surface to keep the height of cell (i, j), which must not be HELD.
void check_mean(const DetailMap& map, int level, int i, int j) {
    const lm::DetailGround surface = over_cell(map, level, i, j);
    const double mean = mean_over_cell(
        i, j, pieces_of(level), [&](double u, double v) { return surface.at(u, v).ground_m; });
    REQUIRE_THAT(mean, WithinAbs(map.ground(i, j), 1e-9));
}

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

// The maps with water that SHORES is checked on.
std::vector<DetailMap> shore_maps() {
    std::vector<DetailMap> all;
    all.push_back(wet_map(24, 24, 100.0));
    all.push_back(wet_map(65, 70, 12.5));
    all.push_back(check_map(0.0));
    all.push_back(check_map(10000.0));
    all.push_back(two_levels_map());
    all.push_back(shallow_margin_map());
    all.push_back(steep_bank_map());
    all.push_back(delta_front_map(100.0, 55.0));
    all.push_back(delta_front_map(25.0, 55.0));
    return all;
}

// A grid of points over a map of shore_maps, centres and the lines between them included.
// They are vertices of level -3, where every finer octave is 0.
template <typename Check>
void for_shore_points(const DetailMap& map, Check check) {
    const bool large = map.ground.nx() > 24;
    for_points(map.ground.nx(), map.ground.ny(), large ? 0.25 : 0.125, check);
}

lm::DetailGround over_map(const DetailMap& map, int level) {
    return {map.source(), level, {0, 0}, {map.ground.nx() - 1.0, map.ground.ny() - 1.0}};
}

// The cells whose centres are the corners of the square that a point is in. `touched` are
// those that count there: all four inside the square, two on an edge, one at a centre.
struct Corners {
    std::array<lm::CellIndex, 4> all;
    std::vector<lm::CellIndex> touched;

    Corners(const DetailMap& map, double u, double v) {
        const int i = static_cast<int>(std::floor(u));
        const int j = static_cast<int>(std::floor(v));
        const int east = std::min(i + 1, map.ground.nx() - 1);
        const int north = std::min(j + 1, map.ground.ny() - 1);
        touched.reserve(4);
        all = {{{i, j}, {east, j}, {i, north}, {east, north}}};
        for (std::size_t k = 0; k < 4; ++k) {
            if ((k % 2 == 0 || u != i) && (k < 2 || v != j)) {
                touched.push_back(all[k]);
            }
        }
    }
};

bool is_wet(const DetailMap& map, lm::CellIndex c) { return map.wet_within(c.i, c.j, 0); }

double drawn_level_of(const DetailMap& map, lm::CellIndex c) {
    return lm::drawn_level(map.ground(c.i, c.j), map.water_at(c.i, c.j));
}

// L.
std::optional<double> held_level(const DetailMap& map, lm::CellIndex c) {
    if (is_wet(map, c)) {
        return drawn_level_of(map, c);
    }
    std::optional<double> highest;
    for (int j = std::max(c.j - 1, 0); j <= std::min(c.j + 1, map.ground.ny() - 1); ++j) {
        for (int i = std::max(c.i - 1, 0); i <= std::min(c.i + 1, map.ground.nx() - 1); ++i) {
            if (is_wet(map, {i, j})) {
                const double level = drawn_level_of(map, {i, j});
                highest = std::max(highest.value_or(level), level);
            }
        }
    }
    return highest;
}

// Whether a cell of the 3 x 3 around (i, j) is drawn as dry.
bool dry_beside(const DetailMap& map, int i, int j) {
    for (int nj = std::max(j - 1, 0); nj <= std::min(j + 1, map.ground.ny() - 1); ++nj) {
        for (int ni = std::max(i - 1, 0); ni <= std::min(i + 1, map.ground.nx() - 1); ++ni) {
            if (!is_wet(map, {ni, nj})) {
                return true;
            }
        }
    }
    return false;
}

// Whether the ground of cell (i, j) differs from the free ground anywhere on a 17 x 17
// grid that includes its borders.
bool is_held(const lm::DetailGround& surface, int i, int j) {
    for (int b = 0; b <= 16; ++b) {
        for (int a = 0; a <= 16; ++a) {
            const double u = i - 0.5 + a / 16.0;
            const double v = j - 0.5 + b / 16.0;
            if (surface.at(u, v).ground_m != surface.free_ground(u, v)) {
                return true;
            }
        }
    }
    return false;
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
    const lm::Field2D<double> water = map.water();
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
        const double ahead = slope_from(height);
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

TEST_CASE("the surface keeps the mean of every cell of a dry map", "[detail]") {
    const DetailMap fine = rough_map(24, 24, 12.5);
    for (int level = -1; level >= lm::detail_finest_level(12.5); --level) {
        for (int j = 0; j < 24; ++j) {
            for (int i = 0; i < 24; ++i) {
                check_mean(fine, level, i, j);
            }
        }
    }
    const DetailMap rough = rough_map(24, 24, 100.0);
    for (int level = -1; level >= lm::detail_finest_level(100.0); --level) {
        for (const lm::CellIndex at : nine_cells) {
            check_mean(rough, level, at.i, at.j);
        }
    }
}

TEST_CASE("the surface keeps the means of a simulated map", "[detail]") {
    for (const double years : {0.0, 10000.0}) {
        const DetailMap map = check_map(years);
        int checked = 0;
        for (int j = 0; j < 64; j += 5) {
            for (int i = 0; i < 64; i += 5) {
                if (map.wet_within(i, j, 2)) {
                    continue;  // "a shore keeps the mean of every cell that is not held"
                }
                ++checked;
                for (int level = -1; level >= -4; --level) {
                    check_mean(map, level, i, j);
                }
            }
        }
        CHECK(checked > 20);
    }
}

TEST_CASE("a finer level's free ground is the coarser one's plus one octave", "[detail]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailGround finest(source, -7, {0, 0}, {14, 14});
    for (int level = -2; level >= -7; --level) {
        const lm::DetailGround fine(source, level, {0, 0}, {14, 14});
        const lm::DetailGround coarse(source, level + 1, {0, 0}, {14, 14});
        for (double v = 0.0; v <= 14.0; v += 0.71) {
            for (double u = 0.0; u <= 14.0; u += 0.37) {
                REQUIRE_THAT(fine.free_ground(u, v) - coarse.free_ground(u, v),
                             WithinAbs(finest.octave(level, u, v), 1e-12));
                // Holding and water take nothing to it.
                const double most = lm::detail_octave_bound(100.0, level) + 1e-12;
                const lm::GroundPoint a = fine.at(u, v);
                const lm::GroundPoint b = coarse.at(u, v);
                REQUIRE(std::abs(a.ground_m - b.ground_m) <= most);
                REQUIRE(std::abs(a.level_m - b.level_m) <= most);
                REQUIRE(a.sand == b.sand);
            }
        }
    }
}

TEST_CASE("a shore is at most half a cell from a wet and from a dry cell", "[detail][shores]") {
    int held_back = 0;
    int water = 0;
    int dry_beside_water = 0;
    for (const DetailMap& map : shore_maps()) {
        CAPTURE(map.ground.nx(), map.ground.dx(), map.world.seed);
        for (const int level : {-1, -3}) {
            const lm::DetailGround surface = over_map(map, level);
            for_shore_points(map, [&](double u, double v) {
                const Corners corners(map, u, v);
                const auto wet = std::ranges::count_if(
                    corners.touched, [&](lm::CellIndex c) { return is_wet(map, c); });
                const lm::GroundPoint point = surface.at(u, v);
                if (wet == 0) {
                    REQUIRE(point.water_depth_m <= 0.0);
                    // Between shore cells the ground itself holds the water back.
                    double lowest = std::numeric_limits<double>::infinity();
                    for (const lm::CellIndex c : corners.touched) {
                        if (!map.wet_within(c.i, c.j, 1)) {
                            return;
                        }
                        lowest = std::min(lowest, held_level(map, c).value());
                    }
                    ++held_back;
                    REQUIRE(point.ground_m >= lowest - 1e-9);
                } else if (wet == std::ssize(corners.touched)) {
                    REQUIRE(point.water_depth_m > 0.99 * lm::shore_least_depth_m);
                } else {
                    ++(point.water_depth_m > 0.0 ? water : dry_beside_water);
                }
            });
        }
    }
    CHECK(held_back > 1000);
    // Between the two the shore is where the ground puts it.
    CHECK(water > 10000);
    CHECK(dry_beside_water > 10000);
}

TEST_CASE("water is level", "[detail][shores]") {
    for (const DetailMap& map : shore_maps()) {
        int water = 0;
        for (const int level : {-1, -3}) {
            const lm::DetailGround surface = over_map(map, level);
            for_shore_points(map, [&](double u, double v) {
                const lm::GroundPoint point = surface.at(u, v);
                if (!(point.water_depth_m > 0.0)) {
                    REQUIRE(point.level_m == point.ground_m);
                    return;
                }
                ++water;
                // Of the corners of every square that touches the point.
                double lowest = std::numeric_limits<double>::infinity();
                const int last_i = std::min(static_cast<int>(std::floor(u)) + 1, map.ground.nx() - 1);
                const int last_j = std::min(static_cast<int>(std::floor(v)) + 1, map.ground.ny() - 1);
                for (int j = std::max(static_cast<int>(std::ceil(v)) - 1, 0); j <= last_j; ++j) {
                    for (int i = std::max(static_cast<int>(std::ceil(u)) - 1, 0); i <= last_i; ++i) {
                        if (is_wet(map, {i, j})) {
                            lowest = std::min(lowest, drawn_level_of(map, {i, j}));
                        }
                    }
                }
                REQUIRE(point.level_m == lowest);
                REQUIRE(point.water_depth_m == lowest - point.ground_m);
            });
        }
        CHECK(water > 1000);
    }
}

TEST_CASE("the ground is held towards the water only, and only near it", "[detail][shores]") {
    int far = 0;
    int raised = 0;
    int lowered = 0;
    int free_edge = 0;
    for (const DetailMap& map : shore_maps()) {
        CAPTURE(map.ground.nx(), map.ground.dx(), map.world.seed);
        std::vector<std::optional<double>> held_to;
        for (int j = 0; j < map.ground.ny(); ++j) {
            for (int i = 0; i < map.ground.nx(); ++i) {
                held_to.push_back(held_level(map, {i, j}));
            }
        }
        for (const int level : {-1, -3}) {
            const lm::DetailGround surface = over_map(map, level);
            for_shore_points(map, [&](double u, double v) {
                const double ground = surface.at(u, v).ground_m;
                const double free = surface.free_ground(u, v);
                const Corners corners(map, u, v);
                double lowest = std::numeric_limits<double>::infinity();
                double highest = -lowest;
                for (const lm::CellIndex c : corners.all) {
                    const std::optional<double>& level_m = held_to[map.ground.index(c.i, c.j)];
                    if (level_m) {
                        lowest = std::min(lowest, *level_m);
                        highest = std::max(highest, *level_m);
                    }
                }
                if (lowest > highest) {
                    ++far;
                    REQUIRE(ground == free);
                    return;
                }
                if (ground > free) {
                    ++raised;
                    REQUIRE(ground <= highest + 1e-9);
                } else if (ground < free) {
                    ++lowered;
                    REQUIRE(ground >= lowest - lm::shore_least_depth_m - 1e-9);
                }
                if (corners.touched.size() == 2 && free >= highest &&
                    std::ranges::none_of(corners.touched, [&](lm::CellIndex c) {
                        return is_wet(map, c);
                    })) {
                    ++free_edge;
                    REQUIRE(ground == free);
                }
            });
        }
    }
    CHECK(far > 10000);
    CHECK(raised > 1000);
    CHECK(lowered > 1000);
    CHECK(free_edge > 1000);
}

TEST_CASE("the ground has no step beside water", "[detail][shores]") {
    constexpr double apart = 1e-9;
    for (const DetailMap& map : shore_maps()) {
        const int nx = map.ground.nx();
        const int ny = map.ground.ny();
        // The points are within 1e-9 cells of vertices of level -4: finer octaves are 0 there.
        const lm::DetailGround surface = over_map(map, -4);
        int pairs = 0;
        const auto check = [&](double u, double v, double to_u, double to_v) {
            ++pairs;
            REQUIRE_THAT(surface.free_ground(u, v),
                         WithinAbs(surface.free_ground(to_u, to_v), 1e-4));
            REQUIRE_THAT(surface.at(u, v).ground_m,
                         WithinAbs(surface.at(to_u, to_v).ground_m, 1e-4));
        };
        // Lines between centres and cell borders, from both sides, at points along them
        // that are on neither.
        for (int j = 1; j < ny - 1; ++j) {
            for (int i = 1; i < nx - 1; ++i) {
                if (!map.wet_within(i, j, 2)) {
                    continue;
                }
                for (const double line : {0.0, 0.5}) {
                    for (double along = -0.4375; along < 0.5; along += 0.125) {
                        check(i + line - apart / 2, j + along, i + line + apart / 2, j + along);
                        check(i + along, j + line - apart / 2, i + along, j + line + apart / 2);
                    }
                }
            }
        }
        CHECK(pairs > 1000);
    }
}

TEST_CASE("a shore keeps the mean of every cell that is not held", "[detail][shores]") {
    int maps_with_free_shore_cells = 0;
    for (const DetailMap& map : shore_maps()) {
        CAPTURE(map.ground.nx(), map.ground.dx(), map.world.seed);
        const bool large = map.ground.nx() > 24;
        int dry = 0;
        int wet = 0;
        for (const int level : {-2, -4, -6}) {
            // The finest level takes 16 000 points a cell.
            const int step = (large ? 3 : 1) * (level == -6 ? 3 : 1);
            for (int j = 0; j < map.ground.ny(); j += step) {
                for (int i = 0; i < map.ground.nx(); i += step) {
                    if (!map.wet_within(i, j, 1)) {
                        continue;
                    }
                    const lm::DetailGround surface = over_cell(map, level, i, j);
                    bool held = is_held(surface, i, j);
                    bool changed = false;
                    if (held) {
                        continue;
                    }
                    const double mean =
                        mean_over_cell(i, j, pieces_of(level), [&](double u, double v) {
                            const double ground = surface.at(u, v).ground_m;
                            held = held || ground != surface.free_ground(u, v);
                            changed = changed || surface.smooth_ground(u, v) !=
                                                     surface.curved_piece(u, v);
                            return ground;
                        });
                    // DEEP WATER takes the mean from wet cells beside land, and no others.
                    const bool is_dry = !is_wet(map, {i, j});
                    if (changed) {
                        REQUIRE(dry_beside(map, i, j));
                    }
                    if (!held && (is_dry || !changed)) {
                        REQUIRE_THAT(mean, WithinAbs(map.ground(i, j), 1e-9));
                        ++(is_dry ? dry : wet);
                    }
                }
            }
        }
        CHECK(wet > 10);
        maps_with_free_shore_cells += dry > 10 ? 1 : 0;
    }
    // On the other two every shore cell is held: the one of 12.5 m cells is all cliffs, and
    // on shallow_margin_map they lie below the lake.
    CHECK(maps_with_free_shore_cells == 7);
}

TEST_CASE("deep water beside land is drawn shallower than its cells", "[detail][shores]") {
    for (const double dx : {100.0, 25.0}) {
        const DetailMap map = delta_front_map(dx, 55.0);
        int beside_land = 0;
        for (int j = 0; j < 24; ++j) {
            for (int i = 0; i < 24; ++i) {
                const lm::DetailGround surface = over_cell(map, -2, i, j);
                if (!is_wet(map, {i, j}) || !dry_beside(map, i, j) || is_held(surface, i, j)) {
                    continue;
                }
                const double mean = mean_over_cell(i, j, pieces_of(-2), [&](double u, double v) {
                    return surface.at(u, v).ground_m;
                });
                REQUIRE(mean > map.ground(i, j));
                ++beside_land;
            }
        }
        CHECK(beside_land > 10);
    }
}

TEST_CASE("deep water beside land makes no step and no crease", "[detail][shores]") {
    // The slope per cell at distance 0 from eight heights h apart, exact up to degree 7.
    constexpr double h = 0.0625;
    const auto slope_from = [](auto height) {
        constexpr std::array<double, 8> weights = {-363.0 / 140.0, 7.0,  -21.0 / 2.0, 35.0 / 3.0,
                                                   -35.0 / 4.0, 21.0 / 5.0, -7.0 / 6.0, 1.0 / 7.0};
        double sum = 0.0;
        for (std::size_t k = 0; k < weights.size(); ++k) {
            sum += weights[k] * height(static_cast<double>(k) * h);
        }
        return sum / h;
    };
    for (const DetailMap& map : {wet_map(24, 24, 100.0), delta_front_map(100.0, 55.0),
                                 delta_front_map(25.0, 55.0)}) {
        const lm::DetailGround surface = over_map(map, -1);
        int mixed = 0;
        // Along a line across a border or a centre line at 0.
        const auto check_line = [&](double u, double v, lm::vec2 along) {
            const auto height = [&](double t) {
                return surface.smooth_ground(u + t * along.x, v + t * along.y);
            };
            constexpr double near_side = -1e-13;
            REQUIRE_THAT(height(-1e-9), WithinAbs(height(0.0), 1e-4));
            REQUIRE_THAT(slope_from(height),
                         WithinAbs(-slope_from([&](double t) {
                                       return height(t == 0.0 ? near_side : -t);
                                   }),
                                   1e-7));
            const double w = surface.land_weight(u, v);
            mixed += w > 0.0 && w < 1.0 ? 1 : 0;
        };
        for (int j = 1; j < 23; ++j) {
            for (int i = 1; i < 23; ++i) {
                if (!map.wet_within(i, j, 3)) {
                    continue;
                }
                for (const double line : {0.0, 0.5}) {
                    for (const double across : {-0.5, -0.3, 0.0, 0.37}) {
                        check_line(i + line, j + across, {1.0, 0.0});
                        check_line(i + across, j + line, {0.0, 1.0});
                    }
                }
            }
        }
        CHECK(mixed > 100);
    }
}

TEST_CASE("only deep water beside land changes the ground", "[detail][shores]") {
    // B and the octaves, as free_ground adds them.
    constexpr int level = -3;
    const auto without = [](const lm::DetailGround& surface, double u, double v) {
        double ground = surface.curved_piece(u, v);
        for (int octave = -2; octave >= level; --octave) {
            ground += surface.octave(octave, u, v);
        }
        return ground;
    };
    const DetailMap shallow = delta_front_map(100.0, 1.5);
    const lm::DetailGround shallow_surface = over_map(shallow, level);
    for_points(24, 24, 0.125, [&](double u, double v) {
        REQUIRE(shallow_surface.free_ground(u, v) == without(shallow_surface, u, v));
    });
    for (const double dx : {100.0, 25.0}) {
        const DetailMap map = delta_front_map(dx, 55.0);
        const lm::DetailGround surface = over_map(map, level);
        int same = 0;
        int changed = 0;
        for_points(24, 24, 0.125, [&](double u, double v) {
            const int i = static_cast<int>(std::floor(u + 0.5));
            const int j = static_cast<int>(std::floor(v + 0.5));
            // All water here is deep.
            const bool near = is_wet(map, {i, j}) ? dry_beside(map, i, j) : map.wet_within(i, j, 2);
            const bool equal = surface.free_ground(u, v) == without(surface, u, v);
            if (!near) {
                REQUIRE(equal);
                ++same;
            } else if (!equal) {
                ++changed;
            }
        });
        CHECK(same > 1000);
        CHECK(changed > 1000);
    }
}

TEST_CASE("a held shore cell comes out higher than its height", "[detail][shores]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    int raised = 0;
    for (int j = 0; j < map.ground.ny(); ++j) {
        for (int i = 0; i < map.ground.nx(); ++i) {
            if (is_wet(map, {i, j}) || !map.wet_within(i, j, 1)) {
                continue;
            }
            const lm::DetailGround surface = over_cell(map, -2, i, j);
            const double mean = mean_over_cell(i, j, pieces_of(-2), [&](double u, double v) {
                return surface.at(u, v).ground_m;
            });
            raised += mean > map.ground(i, j) + 0.01 ? 1 : 0;
        }
    }
    CHECK(raised > 0);
}

TEST_CASE("low land beside deep water is not drawn as mounds", "[detail][shores]") {
    constexpr std::array<const char*, 4> places = {"front", "cape", "bay", "lake"};
    for (const double dx : {100.0, 25.0}) {
        const DetailMap map = delta_front_map(dx, 55.0);
        // How far the curved pieces of z alone rise: what the map has to show.
        std::array<double, places.size()> without = {};
        for (const int level : {-1, -3, -5}) {
            CAPTURE(dx, level);
            const lm::DetailGround surface = over_map(map, level);
            const int per_cell = 1 << -level;
            for (int j = 0; j < 23; ++j) {
                for (int i = 0; i < 23; ++i) {
                    if (is_wet(map, {i, j}) || !map.wet_within(i, j, 2)) {
                        continue;
                    }
                    double highest = -std::numeric_limits<double>::infinity();
                    for (int nj = std::max(j - 1, 0); nj <= j + 1; ++nj) {
                        for (int ni = i - 1; ni <= i + 1; ++ni) {
                            if (!is_wet(map, {ni, nj})) {
                                highest = std::max(highest, map.ground(ni, nj));
                            }
                        }
                    }
                    double& rise = without[i >= 15             ? 3u
                                           : j >= 2 && j < 7   ? 1u
                                           : j >= 9 && j < 14 ? 2u
                                                               : 0u];
                    for (int b = 0; b < per_cell; ++b) {
                        for (int a = 0; a < per_cell; ++a) {
                            const double u = std::max(i - 0.5 + static_cast<double>(a) / per_cell, 0.0);
                            const double v = std::max(j - 0.5 + static_cast<double>(b) / per_cell, 0.0);
                            CAPTURE(u, v);
                            REQUIRE(surface.at(u, v).ground_m <= highest + 3.0);
                            rise = std::max(rise, surface.curved_piece(u, v) - highest);
                        }
                    }
                }
            }
        }
        for (std::size_t k = 0; k < places.size(); ++k) {
            CAPTURE(places[k]);
            CHECK(without[k] > 10.0);
        }
    }
}

TEST_CASE("waters of two levels are held apart by the dry cells between", "[detail][shores]") {
    const DetailMap map = two_levels_map();
    for (const int level : {-1, -3, -6}) {
        const lm::DetailGround surface = over_map(map, level);
        int sea = 0;
        int low = 0;
        int high = 0;
        for_points(9, 16, 0.0625, [&](double u, double v) {
            const lm::GroundPoint point = surface.at(u, v);
            if (u == 3.0 || (v == 9.0 && u >= 3.0)) {
                REQUIRE(point.water_depth_m <= 0.0);
            } else if (point.water_depth_m > 0.0) {
                const double want = u < 3.0 ? 0.0 : v < 9.0 ? 30.0 : 40.0;
                REQUIRE(point.level_m == want);
                ++(u < 3.0 ? sea : v < 9.0 ? low : high);
            }
        });
        CHECK(sea > 1000);
        CHECK(low > 1000);
        CHECK(high > 1000);
        // The cells between hold back the higher of the two, also where z is below it.
        for (double v = 10.0; v <= 14.0; v += 0.0625) {
            REQUIRE(surface.at(3.0, v).ground_m >= 40.0);
        }
        for (double u = 4.0; u <= 7.0; u += 0.0625) {
            REQUIRE(surface.at(u, 9.0).ground_m >= 40.0);
        }
        // Their depth is below the lower one, or that water would be drawn up to the crest.
        for (double v = 4.0; v <= 14.0; v += 0.0625) {
            const lm::GroundPoint point = surface.at(3.0, v);
            REQUIRE(point.water_depth_m == 0.0 - point.ground_m);
        }
        for (double u = 4.0; u <= 7.0; u += 0.0625) {
            const lm::GroundPoint point = surface.at(u, 9.0);
            REQUIRE(point.water_depth_m == 30.0 - point.ground_m);
        }
    }
}

TEST_CASE("a higher lake nearby raises no ground beside a lower water", "[detail][shores]") {
    const DetailMap map = steep_bank_map();
    for (const int level : {-1, -3, -6}) {
        const lm::DetailGround surface = over_map(map, level);
        int below = 0;
        // From the coast's shore cells to the cells between, where only the sea is near.
        for (double v = 0.0; v <= 15.0; v += 0.0625) {
            for (double u = 5.0; u <= 6.0; u += 0.0625) {
                const double free = surface.free_ground(u, v);
                REQUIRE(surface.at(u, v).ground_m <= std::max(free, 0.0));
                below += free < 0.0 ? 1 : 0;
            }
        }
        CHECK(below > 100);
    }
}

TEST_CASE("a lake too shallow to be drawn is dry ground", "[detail][shores]") {
    // On its own it has detail as any ground.
    const DetailMap lone = wet_map(24, 24, 100.0);
    const lm::DetailGround around(lone.source(), -3, {17.5, 4.5}, {18.5, 5.5});
    CHECK(!is_held(around, 18, 5));
    CHECK(around.roughness(18.0, 5.0) > 0.0);
    CHECK(around.at(18.0, 5.0).water_depth_m <= 0.0);

    // Beside drawn water it holds that water back.
    const DetailMap map = shallow_margin_map();
    for (const int level : {-1, -3, -6}) {
        const lm::DetailGround surface = over_map(map, level);
        int held = 0;
        const auto check = [&](double u, double v) {
            const lm::GroundPoint point = surface.at(u, v);
            REQUIRE(point.water_depth_m <= 0.0);
            REQUIRE(point.ground_m >= 30.0);
            held += point.ground_m > surface.free_ground(u, v) ? 1 : 0;
        };
        for (double along = 4.0; along <= 10.0; along += 0.0625) {
            for (const double side : {4.0, 10.0}) {
                check(along, side);
                check(side, along);
            }
        }
        CHECK(held > 100);
    }
}

TEST_CASE("roughness is 0 on a wet cell and the material's on a shore cell",
          "[detail][shores]") {
    for (const DetailMap& map : shore_maps()) {
        DetailMap drained = map;
        drained.fill.lake_depth.fill(0.0);
        drained.fill.sea.fill(0);
        const lm::DetailGround surface = over_map(map, -1);
        const lm::DetailGround dry = over_map(drained, -1);
        for (int j = 0; j < map.ground.ny(); ++j) {
            for (int i = 0; i < map.ground.nx(); ++i) {
                REQUIRE(surface.roughness(i, j) ==
                        (is_wet(map, {i, j}) ? 0.0 : dry.roughness(i, j)));
                REQUIRE(dry.roughness(i, j) > 0.0);
            }
        }
    }
}

TEST_CASE("a point has the same bits whatever box it is asked in", "[detail]") {
    for (const DetailMap& map : {wet_map(24, 24, 100.0), rough_map(2, 2, 100.0),
                                 rough_map(65, 70, 30.0), rough_map(130, 3, 100.0),
                                 two_levels_map(), check_map(10000.0)}) {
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

TEST_CASE("a point beside deep water has the same bits from boxes that start beside it",
          "[detail][shores]") {
    // The weight of land at a point reads the dryness of cells that the box's own do not hold.
    const DetailMap map = delta_front_map(100.0, 55.0);
    const lm::DetailSource source = map.source();
    const lm::vec2 last{23.0, 23.0};
    const lm::DetailGround all(source, -3, {0.0, 0.0}, last);
    for (double along = 0.0; along < 20.0; along += 1.0) {
        for (const double into : {0.2, 0.6}) {
            const double at = along + into;
            const lm::DetailGround from_here(source, -3, {at, at}, last);
            for (double further = 0.0; further <= 3.0; further += 0.25) {
                for (const lm::vec2 point : {lm::vec2{at, at + further}, {at + further, at}}) {
                    REQUIRE(from_here.land_weight(point.x, point.y) ==
                            all.land_weight(point.x, point.y));
                    REQUIRE(from_here.at(point.x, point.y).ground_m ==
                            all.at(point.x, point.y).ground_m);
                }
            }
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
