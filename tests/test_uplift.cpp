// The uplift map (S31, sinking S61, hollows S64a): sim/uplift.hpp, its place in World and snapshots, and
// what a run does with it.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/hash.hpp"
#include "core/rng.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/lakes.hpp"
#include "sim/uplift.hpp"
#include "sim/world.hpp"
#include "same_world.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
using lm::Field2D;
using lm::World;

namespace {

Field2D<std::uint8_t> random_mask(int nx, int ny, std::uint64_t seed, double density) {
    lm::Xoshiro256ss rng(seed);
    Field2D<std::uint8_t> mask(nx, ny, 1.0);
    for (std::uint8_t& value : mask.values()) {
        value = rng.uniform01() < density ? 1 : 0;
    }
    return mask;
}

// Land at +10 from column `coast` on, sea at -10 before it. dx = 100 m.
World straight_coast(int nx, int ny, int coast) {
    World world = flat_world(nx, ny, -10.0);
    for (int j = 0; j < ny; ++j) {
        for (int i = coast; i < nx; ++i) {
            world.bedrock(i, j) = 10.0;
        }
    }
    return world;
}

// terrain_config with a fade.
lm::Config faded_config() {
    lm::Config config = terrain_config();
    config.uplift.fade_inland_m = 1500.0;
    config.uplift.fade_offshore_m = 2500.0;
    return config;
}

Field2D<double> random_ground(int nx, int ny, double dx) {
    lm::Xoshiro256ss rng(61);
    Field2D<double> ground(nx, ny, dx);
    for (double& z : ground.values()) {
        z = 600.0 * rng.uniform01() - 300.0;
    }
    return ground;
}

// Sea at -100 m in the west (8 columns), land at 50 m, and in it a hollow at -100 m from (14, 3)
// to (19, 5). With the outlet in the west only.
Field2D<double> hollow_ground(double dx) {
    Field2D<double> ground(24, 9, dx);
    for (int j = 0; j < 9; ++j) {
        for (int i = 0; i < 24; ++i) {
            const bool hollow = i >= 14 && i <= 19 && j >= 3 && j <= 5;
            ground(i, j) = i < 8 || hollow ? -100.0 : 50.0;
        }
    }
    return ground;
}

}  // namespace

TEST_CASE("squared_distance_to is the exact squared distance to the nearest source",
          "[sim][uplift]") {
    for (const double density : {0.02, 0.2}) {
        const Field2D<std::uint8_t> mask = random_mask(37, 29, 5, density);
        const Field2D<std::int64_t> d2 = lm::squared_distance_to(mask);
        for (int j = 0; j < 29; ++j) {
            for (int i = 0; i < 37; ++i) {
                std::int64_t best = -1;
                for (int q = 0; q < 29; ++q) {
                    for (int p = 0; p < 37; ++p) {
                        if (mask(p, q) != 0) {
                            const std::int64_t d = std::int64_t{p - i} * (p - i) +
                                                   std::int64_t{q - j} * (q - j);
                            best = best < 0 ? d : std::min(best, d);
                        }
                    }
                }
                CAPTURE(i, j, density);
                REQUIRE(d2(i, j) == best);
            }
        }
    }
}

TEST_CASE("squared_distance_to is -1 without a source", "[sim][uplift]") {
    const Field2D<std::uint8_t> none(5, 4, 1.0);
    const Field2D<std::int64_t> d2 = lm::squared_distance_to(none);
    for (const std::int64_t d : d2.values()) {
        CHECK(d == -1);
    }
}

TEST_CASE("a straight coast gives a linear fade in metres", "[sim][uplift]") {
    // Sea in columns 0..9 and land from 10 on; 300 m inland, 500 m offshore.
    const World world = straight_coast(40, 6, 10);
    lm::UpliftConfig config;
    config.fade_inland_m = 300.0;
    config.fade_offshore_m = 500.0;
    const Field2D<double> factor = lm::make_uplift_factor(world.bedrock, west_outlet, config);
    for (int i = 0; i < 40; ++i) {
        // Distance from the coast, positive inland: land cell 10 is 50 m in,
        // sea cell 9 is 50 m out.
        const double inland_m = (i - 10) * 100.0 + 50.0;
        const double expected = std::clamp((inland_m + 500.0) / 800.0, 0.0, 1.0);
        for (int j = 0; j < 6; ++j) {
            CAPTURE(i, j);
            CHECK(factor(i, j) == Approx(expected).margin(1e-15));
        }
    }
    CHECK(factor(10, 2) == Approx(550.0 / 800.0));  // just inland of the coast
    CHECK(factor(9, 2) == Approx(450.0 / 800.0));   // just out to sea
    CHECK(factor(0, 2) == 0.0);                     // 950 m out
    CHECK(factor(39, 2) == 1.0);
}

TEST_CASE("a mirrored or transposed map gives the mirrored or transposed fade, bit for bit",
          "[sim][uplift]") {
    // Random heights around sea level on a square map with every edge an outlet,
    // so that the problem is symmetric.
    lm::Xoshiro256ss rng(11);
    World world = flat_world(41, 41, 0.0);
    for (double& z : world.bedrock.values()) {
        z = 2.0 * rng.uniform01() - 1.0;
    }
    lm::UpliftConfig config;
    config.fade_inland_m = 700.0;
    config.fade_offshore_m = 1100.0;
    const Field2D<double> factor = lm::make_uplift_factor(world.bedrock, all_outlet, config);

    World mirrored = world;
    World transposed = world;
    for (int j = 0; j < 41; ++j) {
        for (int i = 0; i < 41; ++i) {
            mirrored.bedrock(i, j) = world.bedrock(40 - i, j);
            transposed.bedrock(i, j) = world.bedrock(j, i);
        }
    }
    const Field2D<double> m = lm::make_uplift_factor(mirrored.bedrock, all_outlet, config);
    const Field2D<double> t = lm::make_uplift_factor(transposed.bedrock, all_outlet, config);
    std::size_t between = 0;
    for (int j = 0; j < 41; ++j) {
        for (int i = 0; i < 41; ++i) {
            CHECK(m(i, j) == factor(40 - i, j));
            CHECK(t(i, j) == factor(j, i));
            between += factor(i, j) > 0.0 && factor(i, j) < 1.0 ? 1u : 0u;
        }
    }
    CHECK(between > 100);  // the fade is part of what was compared
}

TEST_CASE("without a fade the map is 1 on land and 0 on sea", "[sim][uplift]") {
    const World world = straight_coast(20, 4, 8);
    const Field2D<double> factor = lm::make_uplift_factor(world.bedrock, west_outlet, {});
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 20; ++i) {
            CHECK(factor(i, j) == (i < 8 ? 0.0 : 1.0));
        }
    }
}

TEST_CASE("a map with no sea is 1 and one with no land is 0, whatever the fade", "[sim][uplift]") {
    lm::UpliftConfig config;
    config.fade_inland_m = 1000.0;
    config.fade_offshore_m = 1000.0;
    const auto all_equal = [](const Field2D<double>& field, double value) {
        return std::all_of(field.values().begin(), field.values().end(),
                           [value](double x) { return x == value; });
    };
    CHECK(all_equal(lm::make_uplift_factor(flat_world(9, 7, 5.0).bedrock, all_outlet, config), 1.0));
    CHECK(all_equal(lm::make_uplift_factor(flat_world(9, 7, -5.0).bedrock, all_outlet, config), 0.0));
    // No outlet edge, so no sea: the ground is all land.
    CHECK(all_equal(
        lm::make_uplift_factor(flat_world(9, 7, -5.0).bedrock, lm::BoundaryConfig{}, config), 1.0));
}

TEST_CASE("a fade that is negative or not finite is refused", "[sim][uplift]") {
    const World world = flat_world(5, 5, 1.0);
    lm::UpliftConfig config;
    config.fade_inland_m = -1.0;
    CHECK_THROWS_AS(lm::make_uplift_factor(world.bedrock, all_outlet, config),
                    std::invalid_argument);
    config.fade_inland_m = 0.0;
    config.fade_offshore_m = std::numeric_limits<double>::infinity();
    CHECK_THROWS_AS(lm::make_uplift_factor(world.bedrock, all_outlet, config),
                    std::invalid_argument);
}

TEST_CASE("the broad pattern of a slope is the slope, in heights and depths", "[sim][uplift]") {
    // Smoothing leaves a plane as it is wherever its reach stays on the map. By hand from
    // z = 0.2 (x - 3200 m): z / 100 m up to 1 above the sea, 0.5 * z / 200 m down to -0.5 below.
    struct Case {
        double dx;
        int nx;
        int reach;
        std::vector<std::pair<int, double>> factors;
    };
    for (const Case& c :
         {Case{100.0, 64, 15,
               {{15, -0.5}, {22, -0.475}, {27, -0.225}, {33, 0.3}, {36, 0.9}, {40, 1.0}}},
          Case{400.0, 16, 3, {{3, -0.5}, {6, -0.3}, {8, 0.4}, {9, 1.0}}}}) {
        CAPTURE(c.dx);
        const int ny = 5;
        Field2D<double> ground(c.nx, ny, c.dx);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < c.nx; ++i) {
                ground(i, j) = 0.2 * ((i + 0.5) * c.dx - 3200.0);
            }
        }
        const Field2D<double> factor = lm::make_uplift_factor(ground, west_outlet, broad(500.0));
        for (const auto& [i, expected] : c.factors) {
            REQUIRE(i >= c.reach);
            REQUIRE(i + c.reach < c.nx);
            for (int j = 0; j < ny; ++j) {
                CAPTURE(i, j);
                CHECK(std::abs(factor(i, j) - expected) <= 1e-12);
            }
        }
    }
}

TEST_CASE("smoothed ground keeps the share of a wave that a Gaussian keeps", "[sim][uplift]") {
    // exp(-2 pi^2 s^2 / L^2) of a wave of length L = 3200 m at s = 500 m. Its crests lie on
    // the map's edges, where the mirrored ground goes on with the same wave. 1 m of 100: the
    // cut at 3 s costs 0.3 m at 100 m cells and 0.6 m at 400.
    constexpr double pi = std::numbers::pi;
    const double share = std::exp(-2.0 * pi * pi * 500.0 * 500.0 / (3200.0 * 3200.0));
    CHECK(share == Approx(0.6176).epsilon(1e-4));
    for (const auto& [dx, nx, ny] : {std::tuple{100.0, 64, 24}, {400.0, 16, 6}}) {
        CAPTURE(dx);
        Field2D<double> ground(nx, ny, dx);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                ground(i, j) = 100.0 * std::cos(2.0 * pi * (i + 0.5) * dx / 3200.0);
            }
        }
        const Field2D<double> s = lm::smoothed_ground(ground, 500.0);
        int off = 0;
        for (std::size_t k = 0; k < s.size(); ++k) {
            off += std::abs(s.values()[k] - share * ground.values()[k]) < 1.0 ? 0 : 1;  // or NaN
        }
        CHECK(off == 0);
    }
}

TEST_CASE("a turned or mirrored map gives the turned or mirrored pattern, bit for bit",
          "[sim][uplift]") {
    // At 2000 m and 100 m cells the reach, 60 cells, goes over the shorter side twice.
    for (const auto& [dx, smoothing_m] :
         {std::pair{100.0, 700.0}, {400.0, 700.0}, {100.0, 2000.0}}) {
        Field2D<double> ground = random_ground(41, 29, dx);
        for (int j = 8; j < 20; ++j) {  // a deep hollow that isn't symmetric, in a wall
            for (int i = 12; i < 28; ++i) {
                const bool wall = j == 8 || j == 19 || i == 12 || i == 27 || (i < 16 && j < 12);
                ground(i, j) = wall ? 50.0 : -1000.0;
            }
        }
        const Field2D<double> factor =
            lm::make_uplift_factor(ground, all_outlet, broad(smoothing_m));
        CHECK(std::ranges::count(factor.values(), 0.0) > 100);  // the hollow's, held
        for (int symmetry = 0; symmetry < 8; ++symmetry) {
            CAPTURE(dx, smoothing_m, symmetry);
            CHECK(lm::hash_field(lm::make_uplift_factor(turned_field(ground, symmetry), all_outlet,
                                                        broad(smoothing_m))) ==
                  lm::hash_field(turned_field(factor, symmetry)));
        }
        const auto between_the_ends = [](double f) { return f > -0.5 && f < 1.0 && f != 0.0; };
        CHECK(std::ranges::count_if(factor.values(), between_the_ends) > 100);
    }
}

TEST_CASE("ground that starts in a hollow doesn't sink", "[sim][uplift]") {
    // Without smoothing by hand: z / 100 m above the sea, 0.5 * z / 200 m below.
    for (const double dx : {100.0, 400.0}) {
        CAPTURE(dx);
        const auto factors = [](const Field2D<double>& ground) {
            return lm::make_uplift_factor(ground, west_outlet, broad(0.0));
        };
        const Field2D<double> closed = factors(hollow_ground(dx));
        CHECK(closed(3, 4) == -0.25);
        CHECK(closed(10, 4) == 0.5);
        int off = 0;
        for (int j = 3; j <= 5; ++j) {
            for (int i = 14; i <= 19; ++i) {
                off += closed(i, j) == 0.0 ? 0 : 1;
            }
        }
        CHECK(off == 0);

        // A channel from the sea makes the hollow sea, also over corners only.
        for (const bool corners : {false, true}) {
            CAPTURE(corners);
            Field2D<double> ground = hollow_ground(dx);
            for (int i = 8; i <= 13; ++i) {
                ground(i, corners ? 3 + i % 2 : 4) = -10.0;
            }
            CHECK(factors(ground)(16, 4) == -0.25);
        }

        // A hollow at an edge that is no outlet stays one: the sea comes in at outlets only.
        // With every edge closed there is no sea, so its ground is held too.
        Field2D<double> at_edge = hollow_ground(dx);
        for (int i = 20; i < 24; ++i) {
            at_edge(i, 4) = -100.0;
        }
        CHECK(factors(at_edge)(23, 4) == 0.0);
        CHECK(factors(at_edge)(3, 4) == -0.25);
        CHECK(lm::make_uplift_factor(at_edge, all_outlet, broad(0.0))(23, 4) == -0.25);
        const Field2D<double> no_sea =
            lm::make_uplift_factor(at_edge, lm::BoundaryConfig{}, broad(0.0));
        CHECK(no_sea(3, 4) == 0.0);
        CHECK(no_sea(23, 4) == 0.0);
        CHECK(no_sea(10, 4) == 0.5);

        // Land above 0 m in deep sea sinks with its surroundings. A cell at exactly 0 m that
        // such land cuts off from the sea is a hollow.
        Field2D<double> island(21, 21, dx);
        island.fill(-100.0);
        for (int j = 9; j <= 11; ++j) {
            for (int i = 9; i <= 11; ++i) {
                island(i, j) = 5.0;
            }
        }
        const auto smoothed = [](const Field2D<double>& ground) {
            return lm::make_uplift_factor(ground, west_outlet, broad(500.0));
        };
        CHECK(smoothed(island)(10, 10) < -0.05);
        island(10, 10) = 0.0;
        CHECK(smoothed(island)(10, 10) == 0.0);
        CHECK(smoothed(island)(9, 9) < -0.05);

        // One cell with sea on all eight sides sinks too: above 0 m it is land and no hollow,
        // at exactly 0 m it is sea.
        for (const double height : {5.0, 0.0}) {
            CAPTURE(height);
            Field2D<double> rock(21, 21, dx);
            rock.fill(-100.0);
            rock(10, 10) = height;
            CHECK(smoothed(rock)(10, 10) < -0.05);
        }
    }
}

TEST_CASE("a block is the largest common divisor that 1/120 of the smoothing holds",
          "[sim][uplift]") {
    // By hand from THE BLOCK: m * dx * 120 <= used.
    struct Case {
        int nx, ny;
        double dx, used_m;
        int block;
    };
    for (const Case& c : {
             Case{4096, 4096, 12.5, 6000.0, 4},    // 4 * 12.5 * 120 = 6000, the limit itself
             Case{4096, 4096, 12.5, 5999.0, 2},
             Case{4096, 4096, 2.44140625, 6000.0, 16},  // 32 would be 9375 m
             Case{1024, 1024, 50.0, 6000.0, 1},    // 51.2 km, as the default
             Case{1024, 1024, 25.0, 6000.0, 2},
             Case{360, 30, 100.0, 36000.0, 3},     // odd
             Case{360, 32, 100.0, 36000.0, 2},     // 3 does not divide 32
             Case{4093, 4093, 2.5, 6000.0, 1},     // a prime
             Case{8, 4, 1.0, 1e6, 4},              // no more than the shorter side
             Case{64, 64, 100.0, 0.0, 1},          // no smoothing
         }) {
        CAPTURE(c.nx, c.ny, c.dx, c.used_m);
        CHECK(lm::smoothing_block(c.nx, c.ny, c.dx, c.used_m) == c.block);
        CHECK(lm::smoothing_block(c.ny, c.nx, c.dx, c.used_m) == c.block);
    }
}

TEST_CASE("smoothed in blocks, a slope stays the slope", "[sim][uplift]") {
    // Where the reach, 3 smoothing lengths, stays on the map, in each cell of a block.
    for (const auto& [nx, m] : {std::pair{1600, 2}, {2400, 3}, {3200, 4}}) {
        CAPTURE(m);
        const double dx = 2.0;
        const double smoothing_m = m * dx * lm::smoothing_blocks;
        REQUIRE(lm::smoothing_block(nx, m, dx, smoothing_m) == m);
        Field2D<double> ground(nx, m, dx);
        for (int j = 0; j < m; ++j) {
            for (int i = 0; i < nx; ++i) {
                ground(i, j) = 0.2 * ((i + 0.5) * dx - 1000.0);
            }
        }
        const Field2D<double> s = lm::smoothed_ground(ground, smoothing_m);
        const int reach = 361 * m;
        int off = 0;
        for (int j = 0; j < m; ++j) {
            for (int i = reach; i < nx - reach; ++i) {
                off += std::abs(s(i, j) - ground(i, j)) <= 1e-9 ? 0 : 1;  // or NaN
            }
        }
        CHECK(off == 0);
        // The mirrored ground beyond the lower end raises it there.
        CHECK(s(0, 0) > ground(0, 0) + 1.0);
    }
}

TEST_CASE("smoothing in blocks changes the smoothed ground by 2e-5 of the heights at most",
          "[sim][uplift]") {
    // Rows that are all alike: 4 of them are smoothed in blocks of 4 cells, 5 cell by cell.
    const int nx = 3200;
    const double dx = 1.0;
    REQUIRE(lm::smoothing_block(nx, 4, dx, 500.0) == 4);
    REQUIRE(lm::smoothing_block(nx, 5, dx, 500.0) == 1);
    const Field2D<double> row = random_ground(nx, 1, dx);
    Field2D<double> four(nx, 4, dx);
    Field2D<double> five(nx, 5, dx);
    for (int i = 0; i < nx; ++i) {
        // Noise, long waves and a cliff.
        const double z = row(i, 0) + (i < 1301 ? 0.0 : 400.0) + 100.0 * std::cos(i / 200.0);
        for (int j = 0; j < 5; ++j) {
            five(i, j) = z;
            if (j < 4) {
                four(i, j) = z;
            }
        }
    }
    const auto [low, high] = std::ranges::minmax(five.values());
    const Field2D<double> blocks = lm::smoothed_ground(four, 500.0);
    const Field2D<double> cells = lm::smoothed_ground(five, 500.0);
    int off = 0;
    int same = 0;
    for (int i = 0; i < nx; ++i) {
        const double error = std::abs(blocks(i, 0) - cells(i, 0));
        off += error <= 2e-5 * (high - low) ? 0 : 1;  // or NaN
        same += error == 0.0 ? 1 : 0;
    }
    CAPTURE(low, high);
    CHECK(off == 0);
    CHECK(same < nx);
}

TEST_CASE("smoothed in blocks, a turned or mirrored map gives the same bits", "[sim][uplift]") {
    for (const auto& [nx, ny, m] : {std::tuple{240, 20, 2}, {360, 30, 3}, {480, 40, 4}}) {
        const double smoothing_m = m * 100.0 * lm::smoothing_blocks;
        REQUIRE(lm::smoothing_block(nx, ny, 100.0, smoothing_m) == m);
        const Field2D<double> ground = random_ground(nx, ny, 100.0);
        const Field2D<double> s = lm::smoothed_ground(ground, smoothing_m);
        for (int symmetry = 0; symmetry < 8; ++symmetry) {
            CAPTURE(m, symmetry);
            CHECK(lm::hash_field(
                      lm::smoothed_ground(turned_field(ground, symmetry), smoothing_m)) ==
                  lm::hash_field(turned_field(s, symmetry)));
        }
    }
}

TEST_CASE("a smoothing longer than the map counts as its longer side", "[sim][uplift]") {
    const Field2D<double> ground = random_ground(30, 20, 100.0);
    CHECK(lm::hash_field(lm::smoothed_ground(ground, 1e9)) ==
          lm::hash_field(lm::smoothed_ground(ground, 3000.0)));
    CHECK(lm::hash_field(lm::smoothed_ground(ground, 2900.0)) !=
          lm::hash_field(lm::smoothed_ground(ground, 3000.0)));
}

TEST_CASE("the broad pattern refuses bad keys and ground", "[sim][uplift]") {
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    const Field2D<double> ground = random_ground(6, 5, 100.0);
    const auto make = [&](const std::function<void(lm::UpliftConfig&)>& change) {
        lm::UpliftConfig config = broad(300.0);
        change(config);
        return lm::make_uplift_factor(ground, all_outlet, config);
    };
    CHECK_NOTHROW(make([](lm::UpliftConfig&) {}));
    for (const double share : {-0.1, 1.1, nan}) {
        CAPTURE(share);
        CHECK_THROWS_AS(make([&](lm::UpliftConfig& c) { c.sinking_share = share; }),
                        std::invalid_argument);
    }
    for (const double bad : {-1.0, inf, nan}) {
        CAPTURE(bad);
        CHECK_THROWS_AS(make([&](lm::UpliftConfig& c) { c.smoothing_m = bad; }),
                        std::invalid_argument);
    }
    for (const double bad : {0.0, -1.0, inf, nan}) {
        CAPTURE(bad);
        CHECK_THROWS_AS(make([&](lm::UpliftConfig& c) { c.full_rise_height_m = bad; }),
                        std::invalid_argument);
        CHECK_THROWS_AS(make([&](lm::UpliftConfig& c) { c.full_sinking_depth_m = bad; }),
                        std::invalid_argument);
    }
    for (const double bad : {inf, nan}) {
        CAPTURE(bad);
        Field2D<double> broken = ground;
        broken(2, 3) = bad;
        CHECK_THROWS_AS(lm::make_uplift_factor(broken, all_outlet, broad(300.0)),
                        std::invalid_argument);
    }
    // With nothing sinking the pattern's other keys are not looked at, and with sinking
    // ground the fades are not.
    CHECK_NOTHROW(make([](lm::UpliftConfig& c) {
        c.sinking_share = 0.0;
        c.smoothing_m = -1.0;
        c.full_rise_height_m = 0.0;
        c.full_sinking_depth_m = 0.0;
    }));
    CHECK_NOTHROW(make([](lm::UpliftConfig& c) { c.fade_inland_m = -1.0; }));
}

TEST_CASE("CellRise: outlet cells stay, sea cells rise by their factor, land by its own",
          "[sim][uplift]") {
    const World world = straight_coast(6, 3, 3);  // sea in columns 0..2, west outlet
    const lm::DepressionFill fill = lm::fill_depressions(world.elevation(), west_outlet);
    Field2D<double> factor(6, 3, 100.0);
    factor.fill(0.25);
    const lm::CellRise with_map(8.0, factor, fill);
    const lm::CellRise without_map(8.0, Field2D<double>{}, fill);
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 6; ++i) {
            const std::size_t k = world.bedrock.index(i, j);
            REQUIRE(fill.base_level.values()[k] == (i < 3 ? 1 : 0));
            REQUIRE(fill.sea.values()[k] == (i < 3 ? 1 : 0));
            CHECK(with_map(k) == 2.0);  // sea cells rise too
            CHECK(without_map(k) == (i < 3 ? 0.0 : 8.0));
        }
    }
    // A dry outlet cell does not rise, map or not: land at the west edge.
    World dry = flat_world(4, 3, 5.0);
    const lm::DepressionFill dry_fill = lm::fill_depressions(dry.elevation(), west_outlet);
    Field2D<double> ones(4, 3, 100.0);
    ones.fill(1.0);
    const lm::CellRise dry_rise(8.0, ones, dry_fill);
    for (int j = 0; j < 3; ++j) {
        CHECK(dry_rise(dry.bedrock.index(0, j)) == 0.0);
        CHECK(dry_rise(dry.bedrock.index(1, j)) == 8.0);
    }
    CHECK(dry_rise.largest() == 8.0);

    // Where the map is below 0 all of them sink: a dry outlet cell too, which never rises.
    factor.fill(-0.5);
    const lm::CellRise sinking(8.0, factor, fill);
    CHECK(sinking(world.bedrock.index(0, 1)) == -4.0);  // sea, on the map's edge
    CHECK(sinking(world.bedrock.index(4, 1)) == -4.0);  // land
    ones(0, 1) = -0.5;
    const lm::CellRise dry_sinking(8.0, ones, dry_fill);
    CHECK(dry_sinking(dry.bedrock.index(0, 1)) == -4.0);
    CHECK(dry_sinking(dry.bedrock.index(0, 2)) == 0.0);
}

TEST_CASE("CellRise refuses a map on another grid", "[sim][uplift]") {
    const World world = flat_world(4, 3, 5.0);
    const lm::DepressionFill fill = lm::fill_depressions(world.elevation(), west_outlet);
    CHECK_THROWS_AS(lm::CellRise(1.0, Field2D<double>(5, 5, 100.0), fill), std::invalid_argument);
}

TEST_CASE("a lake whose bed rises unlike its exit has the room that RISE says", "[sim][uplift]") {
    // The lake basin of test_lakes.cpp: an exit at 130 m with two lake cells at
    // 100 m in the middle row (column 1 is the exit, 2 and 3 the lake).
    World world = profile_world({0, 130, 100, 100, 140, 180});
    const lm::DepressionFill fill = lm::fill_depressions(world.elevation(), west_outlet);
    const lm::FlowRouting routing = lm::route_flow(world.elevation(), fill);
    Field2D<double> factor(6, 3, 100.0);
    factor.fill(1.0);
    for (int j = 0; j < 3; ++j) {
        factor(2, j) = 0.5;
        factor(3, j) = 0.5;
    }
    const lm::CellRise rise(10.0, factor, fill);
    const lm::LakeGroups groups =
        lm::find_lake_groups(world.elevation(), fill, routing, rise);
    REQUIRE_FALSE(groups.empty());
    const std::size_t g = static_cast<std::size_t>(groups.slot[1 * 6 + 2]);
    // The surface rises with the exit (130 + 10); each bed by 5 (100 + 5).
    CHECK(groups.capacity[g] == 2.0 * (140.0 - 105.0));
    // With every rise equal the room is the lake depth, as before.
    factor.fill(1.0);
    const lm::LakeGroups same =
        lm::find_lake_groups(world.elevation(), fill, routing, lm::CellRise(10.0, factor, fill));
    CHECK(same.capacity[static_cast<std::size_t>(same.slot[1 * 6 + 2])] == 60.0);
    // A bed that rises more than its exit leaves no room.
    Field2D<double> exit_slow(6, 3, 100.0);
    exit_slow.fill(1.0);
    for (int j = 0; j < 3; ++j) {
        exit_slow(1, j) = 0.0;
    }
    const lm::LakeGroups none = lm::find_lake_groups(world.elevation(), fill, routing,
                                                     lm::CellRise(40.0, exit_slow, fill));
    CHECK(none.capacity[static_cast<std::size_t>(none.slot[1 * 6 + 2])] == 0.0);
}

TEST_CASE("a generated world carries the map of its starting ground", "[sim][uplift]") {
    const lm::Config config = faded_config();
    const World world = lm::generate_world(config);
    const Field2D<double> expected =
        lm::make_uplift_factor(world.bedrock, config.boundary, config.uplift);
    CHECK(lm::hash_field(world.uplift_factor) == lm::hash_field(expected));
    CHECK(world.uplift_factor.nx() == world.bedrock.nx());
    const auto [low, high] = std::minmax_element(world.uplift_factor.values().begin(),
                                                 world.uplift_factor.values().end());
    CHECK(*low < 0.1);
    CHECK(*high == 1.0);
}

TEST_CASE("the map is saved and loaded with the world, and a file without one loads empty",
          "[sim][uplift][snapshot]") {
    const lm::Config config = faded_config();
    const World world = lm::generate_world(config);
    REQUIRE_FALSE(world.uplift_factor.empty());
    check_same(save_and_load(world, "uplift_map.lmsnap"), world);

    lm::Snapshot snapshot = lm::to_snapshot(world, "");
    const auto is_map = [](const auto& field) { return field.name == lm::uplift_factor_name; };
    snapshot.fields.erase(std::remove_if(snapshot.fields.begin(), snapshot.fields.end(), is_map),
                          snapshot.fields.end());
    const lm::LoadedWorld loaded = lm::world_from_snapshot(snapshot, {1.0, 1.0});
    CHECK(loaded.world.uplift_factor.empty());
    CHECK(lm::world_difference(loaded.world, world).value_or("") == "uplift");

    // A value outside -1 to 1, or not a number, is refused.
    World sinking = world;
    sinking.uplift_factor.values()[3] = -1.0;
    check_same(save_and_load(sinking, "uplift_map_sinking.lmsnap"), sinking);
    for (const double bad : {1.5, -1.1, std::numeric_limits<double>::quiet_NaN()}) {
        World broken = world;
        broken.uplift_factor.values()[3] = bad;
        CHECK_THROWS_AS(lm::world_from_snapshot(lm::to_snapshot(broken, ""), {1.0, 1.0}),
                        std::invalid_argument);
    }
    // A map on another grid is not saved.
    World wrong = world;
    wrong.uplift_factor = Field2D<double>(3, 3, world.bedrock.dx());
    CHECK_THROWS_AS(lm::to_snapshot(wrong, ""), std::invalid_argument);
}

TEST_CASE("a step refuses a map on another grid and changes nothing", "[sim][uplift]") {
    World world = lm::generate_world(terrain_config());
    world.uplift_factor = Field2D<double>(3, 3, world.bedrock.dx());
    world.forcing = {0.001, 1.0};
    const World before = world;
    CHECK_THROWS_AS(step_once(world, all_outlet, no_erosion), std::invalid_argument);
    check_same(world, before);
}

TEST_CASE("without a fade a run gives the ground of a world with no map, bit for bit",
          "[sim][uplift][evolution]") {
    // In one step the sea is that of the start, so M3's rule (found again every
    // step) and a frozen no-fade map are the same rule. Later steps differ where
    // a delta made land: the map holds it at 0, M3's rule raises it.
    const lm::Config config = terrain_config();
    const lm::ErosionConfig erosion = one_material(1e-5, 0.5, 1.0, 0.5);
    const lm::HillslopeConfig creep{0.01};
    World with_map = lm::generate_world(config);
    World without_map = with_map;
    without_map.uplift_factor = Field2D<double>{};
    lm::CommandQueue none;
    const lm::RunResult a =
        lm::run(with_map, none, config.boundary, {erosion, creep, test_delta, no_slides},
                1000.0 * year, 1);
    const lm::RunResult b =
        lm::run(without_map, none, config.boundary, {erosion, creep, test_delta, no_slides},
                1000.0 * year, 1);
    CHECK(lm::hash_field(with_map.bedrock) == lm::hash_field(without_map.bedrock));
    CHECK(lm::hash_field(with_map.sediment) == lm::hash_field(without_map.sediment));
    CHECK(a.rock_balances());
    CHECK(b.rock_balances());
    CHECK(std::abs(a.rock.inputs.value() - b.rock.inputs.value()) <=
          1e-12 * std::abs(b.rock.inputs.value()));
}

TEST_CASE("the ledger closes with uplift on the sea bed, and the sea bed rises",
          "[sim][uplift][evolution]") {
    const lm::Config config = faded_config();
    for (const double g : {0.0, 0.5}) {
        CAPTURE(g);
        World world = lm::generate_world(config);
        const Field2D<double> start = world.bedrock;
        const lm::DepressionFill fill = lm::fill_depressions(start, config.boundary);
        std::size_t raised_sea = 0;
        lm::CommandQueue none;
        const lm::ErosionConfig erosion = one_material(1e-5, 0.5, 1.0, g);
        const lm::RunResult result = lm::run(
                world, none, config.boundary,
                {erosion, lm::HillslopeConfig{0.01}, test_delta, no_slides}, 500.0 * year, 30);
        for (std::size_t k = 0; k < start.size(); ++k) {
            const bool sea = fill.sea.values()[k] != 0;
            raised_sea += sea && world.bedrock.values()[k] > start.values()[k] ? 1u : 0u;
        }
        CHECK(raised_sea > 0);
        CAPTURE(result.rock.residual(), result.rock_limit_m3);
        CHECK(result.rock_balances());
        CHECK(result.rock.inputs.value() > 0.0);
    }
}

TEST_CASE("with a fade, a run saved and continued gives the same world as one run",
          "[sim][uplift][evolution]") {
    const lm::Config config = faded_config();
    const lm::ErosionConfig erosion = one_material(1e-5, 0.5, 1.0, 0.5);
    const lm::HillslopeConfig creep{0.01};
    World whole = lm::generate_world(config);
    World first = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, {erosion, creep, test_delta, no_slides}, 1000.0 * year,
            10);
    lm::run(first, none, config.boundary, {erosion, creep, test_delta, no_slides}, 1000.0 * year,
            4);
    World second = save_and_load(first, "uplift_split.lmsnap");
    lm::run(second, none, config.boundary, {erosion, creep, test_delta, no_slides}, 1000.0 * year,
            6);
    check_same(second, whole);
}

TEST_CASE("ground without rivers sinks and rises by speed times time", "[sim][uplift][evolution]") {
    // 50 kyr at 1 mm a year: half of the map sinks at half the rate, half rises.
    for (const double dx : {100.0, 400.0}) {
        for (const double height : {100.0, -300.0}) {
            for (const double dt_yr : {500.0, 5000.0}) {
                CAPTURE(dx, height, dt_yr);
                constexpr int nx = 12;
                constexpr int ny = 9;
                World world = flat_world(nx, ny, height, dx);
                world.forcing = {0.001, 1.0};
                world.uplift_factor = Field2D<double>(nx, ny, dx);
                for (int j = 0; j < ny; ++j) {
                    for (int i = 0; i < nx; ++i) {
                        world.uplift_factor(i, j) = i < nx / 2 ? -0.5 : 1.0;
                    }
                }
                lm::CommandQueue none;
                const lm::RunResult result =
                    lm::run(world, none, all_outlet, {no_erosion, no_creep, test_delta, no_slides},
                            dt_yr * year, static_cast<std::int64_t>(50000.0 / dt_yr));
                int rising = 0;
                int off = 0;
                for (int j = 0; j < ny; ++j) {
                    for (int i = 0; i < nx; ++i) {
                        const bool edge = i == 0 || j == 0 || i == nx - 1 || j == ny - 1;
                        const bool stays = i >= nx / 2 && edge && height > 0.0;
                        const double moved = i < nx / 2 ? -25.0 : stays ? 0.0 : 50.0;
                        rising += moved > 0.0 ? 1 : 0;
                        // Or NaN.
                        off += std::abs(world.bedrock(i, j) - (height + moved)) <= 1e-9 ? 0 : 1;
                    }
                }
                CHECK(off == 0);
                CHECK(result.sinking_m3.value() ==
                      Approx(25.0 * (nx / 2 * ny) * dx * dx).epsilon(1e-12));
                CHECK(result.uplift_m3.value() == Approx(50.0 * rising * dx * dx).epsilon(1e-12));
                CHECK(result.rock_balances());
            }
        }
    }
}

TEST_CASE("a hollow inland stays while the sea floor sinks", "[sim][uplift][evolution]") {
    // 50 kyr at 1 mm a year with factors of -0.25, 0.5 and 0, on 72 cells of sea and 18 of hollow.
    // The land's edges are closed but for the west, which is sea.
    for (const double dt_yr : {500.0, 5000.0}) {
        CAPTURE(dt_yr);
        World world = flat_world(24, 9, 0.0, 100.0);
        world.bedrock = hollow_ground(100.0);
        world.uplift_factor = lm::make_uplift_factor(world.bedrock, west_outlet, broad(0.0));
        world.forcing = {0.001, 1.0};
        lm::CommandQueue none;
        const lm::RunResult result =
            lm::run(world, none, west_outlet, {no_erosion, no_creep, test_delta, no_slides},
                    dt_yr * year, static_cast<std::int64_t>(50000.0 / dt_yr));
        CHECK(world.bedrock(16, 4) == -100.0);
        CHECK(world.bedrock(3, 4) == Approx(-112.5).epsilon(1e-12));
        CHECK(world.bedrock(10, 4) == Approx(75.0).epsilon(1e-12));
        CHECK(result.sinking_m3.value() == Approx(12.5 * 72 * 1e4).epsilon(1e-12));
        CHECK(result.rock_balances());
    }
}

TEST_CASE("the ledger closes with sinking ground and every process",
          "[sim][uplift][evolution]") {
    const lm::Config config = sinking_config();
    const World start = lm::generate_world(config);
    CHECK(std::ranges::count_if(start.uplift_factor.values(), [](double f) { return f < 0.0; }) ==
          1110);
    for (const double g : {0.0, 0.5}) {
        for (const double dt_yr : {500.0, 5000.0}) {
            CAPTURE(g, dt_yr);
            World world = start;
            lm::CommandQueue none;
            const lm::RunResult result = lm::run(world, none, config.boundary,
                                                 with_every_process(g), dt_yr * year, 10);
            CAPTURE(result.rock.residual(), result.rock_limit_m3);
            CHECK(result.rock_balances());
            CHECK(result.sinking_m3.value() > 0.0);
            CHECK(result.uplift_m3.value() > 0.0);
            CHECK((result.floor_cells > 0) == (g > 0.0));  // only a step with THE LOAD has floors
        }
    }
}

TEST_CASE("with sinking ground, a run saved and continued gives the same world as one run",
          "[sim][uplift][evolution]") {
    const lm::Config config = sinking_config();
    const lm::Processes processes = with_every_process(0.5);
    World whole = lm::generate_world(config);
    World first = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, processes, 1000.0 * year, 10);
    lm::run(first, none, config.boundary, processes, 1000.0 * year, 4);
    World second = save_and_load(first, "uplift_sinking_split.lmsnap");
    lm::run(second, none, config.boundary, processes, 1000.0 * year, 6);
    check_same(second, whole);
}
