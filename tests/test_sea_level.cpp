// The height of the sea over time (S62): the curve of core/sea_level.hpp, and worlds whose
// water, rivers and deltas follow it (THE LEVEL OF A STEP, sim/evolution.hpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/sea_level.hpp"
#include "core/units.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

using lm::SeaCurve;
using lm::World;

namespace {

// The fall of an ice age, and the lengths of configs/default.toml.
constexpr SeaCurve ice_age{120.0, 80'000.0, 10'000.0, 10'000.0};

struct Point {
    double kyr;
    double level_m;
};

// Every process of a step: rivers that carry their load, over gravel, with valley floors
// (both only with g above 0), creep, slides, deltas and fans in lakes.
lm::Processes every_process(double g) {
    lm::Processes processes = with_every_process(g);
    processes.erosion.k_sediment = 2.5e-5;
    processes.erosion.gravel_scale_m = 1.0;
    return processes;
}

// The small world with ground that sinks, and a sea that moves.
lm::Config moving_config() {
    lm::Config config = sinking_config();
    config.sea = ice_age;
    return config;
}

// A valley 16 km long and 6.4 km wide that falls west to an open edge: 1 in 100 on the sea
// floor, 1 in 25 on land. Its sea falls 60 m in 40 kyr and is back in 10.
World valley_to_the_sea(double dx) {
    World world =
        flat_world(static_cast<int>(16'000.0 / dx), static_cast<int>(6'400.0 / dx), 0.0, dx);
    for (int j = 0; j < world.bedrock.ny(); ++j) {
        for (int i = 0; i < world.bedrock.nx(); ++i) {
            const double x = world.bedrock.cell_x(i);
            const double y = world.bedrock.cell_y(j);
            world.bedrock(i, j) = 0.01 * (x - 9000.0) + 0.02 * std::abs(y - 3200.0) +
                                  (x > 9000.0 ? 0.03 * (x - 9000.0) : 0.0);
        }
    }
    world.forcing = {0.0, 1.0};
    world.sea = {60.0, 40'000.0, 10'000.0, 10'000.0};
    return world;
}

}  // namespace

TEST_CASE("the sea falls, rises, stays high and starts over", "[core][sea]") {
    const auto check = [](const SeaCurve& curve, const std::vector<Point>& points) {
        for (const auto& [kyr, level_m] : points) {
            CAPTURE(curve.fall_yr, kyr);
            const double level = lm::sea_level_at(curve, kyr * 1000.0 * year);
            CHECK(std::abs(level - level_m) <= 1e-12);
            CHECK_FALSE((level == 0.0 && std::signbit(level)));  // 0, never -0
        }
    };
    // 1.5 m down in 1000 years, then 12 m up.
    check(ice_age, {{0.0, 0.0},
                    {1.0, -1.5},
                    {40.0, -60.0},
                    {80.0, -120.0},
                    {81.0, -108.0},
                    {85.0, -60.0},
                    {90.0, 0.0},
                    {95.0, 0.0},
                    {100.0, 0.0},
                    {180.0, -120.0},
                    {497.0, 0.0}});
    // Three different lengths, so that none can stand in for another: 7.5 m down in 1000 years,
    // 15 m up, a cycle of 28 kyr.
    check({120.0, 16'000.0, 8'000.0, 4'000.0}, {{10.0, -75.0},
                                                {16.0, -120.0},
                                                {17.0, -105.0},
                                                {20.0, -60.0},
                                                {24.0, 0.0},
                                                {26.0, 0.0},
                                                {28.0, 0.0},
                                                {38.0, -75.0}});
    // Whole years are exact in seconds, so 1000 cycles later the level is the same bit for bit.
    CHECK(lm::sea_level_at(ice_age, 100'033'000.0 * year) ==
          lm::sea_level_at(ice_age, 33'000.0 * year));
}

TEST_CASE("a sea that falls by 0 stays at 0, whatever its other lengths", "[core][sea]") {
    for (const SeaCurve& curve : {SeaCurve{}, SeaCurve{0.0, 3.0, 7.0, 11.0},
                                  SeaCurve{0.0, 80'000.0, 10'000.0, 10'000.0}}) {
        CAPTURE(curve.fall_yr, curve.rise_yr, curve.high_yr);
        CHECK_FALSE(curve.moves());
        CHECK_NOTHROW(lm::check_sea_curve(curve));
        for (const double years : {-1.0, 0.0, 1.5, 5.0, 40'000.0, 85'000.0, 1e8}) {
            CAPTURE(years);
            const double level = lm::sea_level_at(curve, years * year);
            CHECK(level == 0.0);
            CHECK_FALSE(std::signbit(level));
        }
    }
}

TEST_CASE("the sea's moment is the part of its cycle and the years left", "[core][sea]") {
    const auto check = [](const SeaCurve& curve, double kyr, lm::SeaPart part, double left_yr) {
        CAPTURE(kyr);
        const lm::SeaMoment moment =
            lm::sea_moment_at(curve, kyr * 1000.0 * lm::seconds_per_year);
        CHECK(moment.part == part);
        CHECK_THAT(moment.left_yr, Catch::Matchers::WithinAbs(left_yr, 1e-6));
    };
    using enum lm::SeaPart;
    check(ice_age, 0.0, falling, 80'000.0);
    check(ice_age, 40.0, falling, 40'000.0);
    check(ice_age, 80.0, rising, 10'000.0);
    check(ice_age, 85.0, rising, 5'000.0);
    check(ice_age, 90.0, high, 10'000.0);
    check(ice_age, 95.0, high, 5'000.0);
    check(ice_age, 100.0, falling, 80'000.0);
    check(ice_age, 497.0, high, 3'000.0);
    SeaCurve never_high = ice_age;
    never_high.high_yr = 0.0;
    check(never_high, 90.0, falling, 80'000.0);
}

TEST_CASE("the lowest level is the one at the end of the fall", "[core][sea]") {
    CHECK(lm::lowest_sea_level(ice_age) == -120.0);
    CHECK(lm::lowest_sea_level(ice_age) ==
          lm::sea_level_at(ice_age, 80'000.0 * lm::seconds_per_year));
    CHECK(lm::lowest_sea_level(SeaCurve{}) == 0.0);
    CHECK_FALSE(std::signbit(lm::lowest_sea_level(SeaCurve{})));
}

TEST_CASE("a curve of the sea with a bad number is refused", "[core][sea]") {
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();
    CHECK(ice_age.moves());
    CHECK_NOTHROW(lm::check_sea_curve(ice_age));
    CHECK_NOTHROW(lm::check_sea_curve({120.0, 80'000.0, 10'000.0, 0.0}));  // never stays high

    const auto refused = [](const SeaCurve& curve) {
        CAPTURE(curve.fall_m, curve.fall_yr, curve.rise_yr, curve.high_yr);
        CHECK_THROWS_AS(lm::check_sea_curve(curve), std::invalid_argument);
    };
    for (const double bad : {-1.0, nan, inf, -inf}) {
        refused({bad, 80'000.0, 10'000.0, 10'000.0});
        for (const double fall_m : {0.0, 120.0}) {
            refused({fall_m, bad, 10'000.0, 10'000.0});
            refused({fall_m, 80'000.0, bad, 10'000.0});
            refused({fall_m, 80'000.0, 10'000.0, bad});
        }
    }
    // A length of 0 only where the sea moves: SeaCurve{} has three.
    refused({120.0, 0.0, 10'000.0, 10'000.0});
    refused({120.0, 80'000.0, 0.0, 10'000.0});
}

TEST_CASE("a new world has its config's curve if that moves the sea", "[sim][sea]") {
    lm::Config config = terrain_config();
    CHECK(lm::generate_world(config).sea == SeaCurve{});
    // Worlds with a fixed sea are equal whatever the other three keys say.
    config.sea = {0.0, 80'000.0, 10'000.0, 10'000.0};
    CHECK(lm::generate_world(config).sea == SeaCurve{});
    config.sea = ice_age;
    CHECK(lm::generate_world(config).sea == ice_age);
}

TEST_CASE("worlds with different curves of the sea are different", "[sim][sea]") {
    const World world = lm::generate_world(layered_config(20.0, 0.5));
    World other = world;
    other.sea = ice_age;
    CHECK(lm::world_difference(world, other) == "sea");
    other.time_s = 1.0;
    CHECK(lm::world_difference(world, other) == "sea");  // the first in the order of the header
    other.geology = {};
    CHECK(lm::world_difference(world, other) == "geology");
    other = world;
    other.sea = ice_age;
    World longer = other;
    longer.sea.high_yr += 1.0;
    CHECK(lm::world_difference(other, longer) == "sea");
}

TEST_CASE("the sea leaves a ramp column by column and comes back", "[sim][sea]") {
    constexpr int columns = 240;
    for (const double dx : {100.0, 400.0}) {
        lm::Field2D<double> ramp(columns, 3, dx);
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < columns; ++i) {
                ramp(i, j) = -200.0 + i;
            }
        }
        struct Shore {
            double kyr;
            double level_m;
            int sea_columns;  // -200 + i <= level: the column at the level is sea
        };
        for (const auto& [kyr, level_m, sea_columns] :
             {Shore{0.0, 0.0, 201}, Shore{40.0, -60.0, 141}, Shore{80.0, -120.0, 81},
              Shore{90.0, 0.0, 201}, Shore{100.0, 0.0, 201}}) {
            CAPTURE(dx, kyr);
            std::vector<lm::Timing> timings;
            const lm::GroundWater water =
                lm::ground_water(ramp, west_outlet, lm::sea_level_at(ice_age, kyr * 1000.0 * year),
                                 1.0, timings);
            CHECK(water.fill.sea_level_m == level_m);
            int in_row = 0;
            std::size_t wrong = 0;
            for (int j = 0; j < 3; ++j) {
                for (int i = 0; i < columns; ++i) {
                    const bool sea = i < sea_columns;
                    in_row += j == 1 && water.fill.sea(i, j) != 0 ? 1 : 0;
                    wrong += (water.fill.sea(i, j) != 0) != sea ? 1 : 0;
                    // The ramp has no hollow: the water is the sea's, and else the ground.
                    wrong += water.fill.filled(i, j) != (sea ? level_m : ramp(i, j)) ? 1 : 0;
                }
            }
            CHECK(in_row == sea_columns);
            CHECK(wrong == 0);
        }
    }
}

TEST_CASE("a step at a level of -60 m is the step at 0 m on ground 60 m higher", "[sim][sea]") {
    // Only heights over the sea count. The two worlds part by rounding alone, 2e-13 m in the
    // trials, but after a few steps one rounding can send a river another way. So this is one
    // step, on ground without a tie.
    const lm::Processes processes = every_process(0.5);
    for (const double width_m : {12'800.0, 25'600.0}) {  // cells of 200 and 400 m
        lm::Config config = terrain_config();
        config.map.width_m = width_m;
        World start = lm::generate_world(config);
        start.uplift_factor = {};  // made from the heights above 0
        REQUIRE(start.geology.uniform());
        REQUIRE(lm::summarise_lakes(lm::fill_depressions(start.bedrock, config.boundary)).cells >
                0);
        for (const double dt_yr : {500.0, 5000.0}) {
            // Rising, a delta goes on over land (THE BACKFILL, sim/fan.hpp), so there the other
            // step is one that ends at 0 m and rises too.
            struct Pair {
                double end_yr;
                bool rises;
            };
            for (const auto& [end_yr, rises] : {Pair{40'000.0, false}, Pair{85'000.0, true}}) {
                World fixed = start;
                if (rises) {
                    fixed.sea = ice_age;
                    fixed.time_s = (90'000.0 - dt_yr) * year;
                }
                std::vector<lm::Timing> timings;
                const lm::StepReport report =
                    lm::advance(fixed, config.boundary, processes, dt_yr * year, timings);
                REQUIRE(report.delta_m3 > 0.0);
                CAPTURE(width_m, dt_yr, end_yr);
                World moving = start;
                for (double& z : moving.bedrock.values()) {
                    z -= 60.0;
                }
                moving.sea = ice_age;
                moving.time_s = (end_yr - dt_yr) * year;
                lm::advance(moving, config.boundary, processes, dt_yr * year, timings);
                for (double& z : moving.bedrock.values()) {
                    z += 60.0;
                }
                CHECK(largest_difference(moving.bedrock, fixed.bedrock) <= 1e-9);
                CHECK(largest_difference(moving.sediment, fixed.sediment) <= 1e-9);
            }
        }
    }
}

TEST_CASE("the land that a delta builds stands at the level of its step", "[sim][sea]") {
    // The processes of configs/default.toml, but for the flattest topset that a config may have
    // and no roughness: a fan's land then rises 0.1 m in 100 km.
    const lm::Processes processes{{.k = 1.5e-5,
                                   .m = 0.5,
                                   .n = 1.0,
                                   .g = 1.0,
                                   .k_sediment = 3.75e-5,
                                   .g_sediment = 1.0,
                                   .channel_area_m2 = 50'000.0,
                                   .gravel_scale_m = 1.0},
                                  {0.4},
                                  {.topset_slope = lm::min_delta_slope,
                                   .foreset_slope = 0.05,
                                   .roughness = 0.0,
                                   .kept_share = 0.5,
                                   .lake_topset_slope = 0.001},
                                  {0.6, 0.8, 1.5},
                                  {3.0e-10, 1.2e-10, 321.0}};
    constexpr double none = -std::numeric_limits<double>::infinity();
    struct Steps {
        double dt_yr;
        int count;
    };
    for (const double dx : {100.0, 200.0}) {
        // The first falls all along; the second falls to -60 m in 8 steps and rises in 2.
        for (const auto& [dt_yr, count] : {Steps{500.0, 12}, Steps{5000.0, 10}}) {
            World world = valley_to_the_sea(dx);
            int without_land = 0;
            for (int step = 1; step <= count; ++step) {
                const double kyr = step * dt_yr / 1000.0;  // at the step's end
                const double level_m = kyr <= 40.0 ? -1.5 * kyr : -60.0 + 6.0 * (kyr - 40.0);
                const lm::Field2D<double> before = world.elevation();
                const lm::DepressionFill fill =
                    lm::fill_depressions(before, west_outlet, level_m);
                std::vector<lm::Timing> timings;
                lm::advance(world, west_outlet, processes, dt_yr * year, timings);
                const lm::Field2D<double> after = world.elevation();
                double highest = none;  // of the sea cells that rose
                for (std::size_t c = 0; c < after.size(); ++c) {
                    if (fill.sea.values()[c] != 0 && after.values()[c] > before.values()[c]) {
                        highest = std::max(highest, after.values()[c]);
                    }
                }
                if (highest == none) {
                    ++without_land;
                    continue;
                }
                CAPTURE(dx, dt_yr, step, level_m, highest);
                CHECK(highest >= level_m - 1e-9);
                CHECK(highest <= level_m + 0.1);
            }
            CAPTURE(dx, dt_yr);
            CHECK(without_land <= 1);
        }
    }
}

TEST_CASE("a delta dams the river behind it, and less so while the sea rises", "[sim][sea]") {
    // One step from the same ground to the same level, so only the way there differs. The delta
    // of a river rises to H over the sea at the old shore, and the bed behind it from 0 at a
    // slope s. Where the fan stops at the shore, the bed right behind it lies under a pond as
    // deep as H. Where it goes on (THE BACKFILL, sim/fan.hpp) it falls inland at the topset
    // slope t and meets the bed H / (s + t) away, so the pond is H * t / (s + t) deep there.
    constexpr double s = 0.003;
    constexpr double t = 0.001;
    lm::Processes processes = every_process(1.0);
    processes.delta = {.topset_slope = t,
                       .foreset_slope = 0.05,
                       .roughness = 0.0,
                       .kept_share = 0.5,
                       .lake_topset_slope = 0.001};
    for (const double dx : {100.0, 200.0}) {
        // Open sea 20 m deep, and from 3 km on a valley with walls of 1 in 20, of which the
        // first 3 km are under the sea.
        World start =
            flat_world(static_cast<int>(16'000.0 / dx), static_cast<int>(6'400.0 / dx), 0.0, dx);
        const int middle = start.bedrock.ny() / 2;
        for (int j = 0; j < start.bedrock.ny(); ++j) {
            for (int i = 0; i < start.bedrock.nx(); ++i) {
                const double x = start.bedrock.cell_x(i);
                start.bedrock(i, j) =
                    x < 3'000.0 ? -80.0
                                : -60.0 + s * (x - 6'000.0) + 0.05 * dx * std::abs(j - middle);
            }
        }
        start.forcing = {0.0, 1.0};
        start.sea = ice_age;
        const lm::Field2D<std::uint8_t> sea =
            lm::fill_depressions(start.bedrock, west_outlet, -60.0).sea;
        struct Pond {
            double top_m = 0.0;  // H
            double depth_m = 0.0;
        };
        const auto pond = [&](double end_yr) {
            World world = start;
            world.time_s = (end_yr - 1000.0) * year;
            std::vector<lm::Timing> timings;
            lm::advance(world, west_outlet, processes, 1000.0 * year, timings);
            const lm::Field2D<double> z = world.elevation();
            Pond found;
            for (int i = 0; i < z.nx(); ++i) {
                if (sea(i, middle) != 0) {
                    found.top_m = std::max(found.top_m, z(i, middle) + 60.0);
                }
            }
            const lm::DepressionFill after = lm::fill_depressions(z, west_outlet, -60.0);
            found.depth_m = *std::ranges::max_element(after.lake_depth.values());
            return found;
        };
        const Pond falling = pond(40'000.0);
        const Pond rising = pond(85'000.0);
        CAPTURE(dx, falling.top_m, falling.depth_m, rising.top_m, rising.depth_m);
        REQUIRE(falling.top_m > 1.5);
        REQUIRE(rising.top_m > 1.0);
        // The first cell of the bed is at most a cell inland; the cells can miss the meeting
        // point by one.
        CHECK(std::abs(falling.depth_m - falling.top_m) <= s * dx);
        CHECK(std::abs(rising.depth_m - rising.top_m * t / (s + t)) <= (s + t) * dx);
    }
}

TEST_CASE("a step that starts a rounding before the sea stands is one of a standing sea",
          "[sim][sea]") {
    lm::Processes processes = every_process(1.0);
    World start = valley_to_the_sea(100.0);
    start.sea = ice_age;
    const auto after = [&](double start_s) {
        World world = start;
        world.time_s = start_s;
        std::vector<lm::Timing> timings;
        lm::advance(world, west_outlet, processes, 1000.0 * year, timings);
        return world.elevation();
    };
    const double stands_s = 90'000.0 * year;
    const lm::Field2D<double> standing = after(stands_s);
    // The least rounding, and two hours, near what 98,000 steps of 909.09 yr add up to.
    for (const double before_s : {std::nextafter(stands_s, 0.0), stands_s - 7200.0}) {
        REQUIRE(lm::sea_level_at(ice_age, before_s) < 0.0);
        CHECK(largest_difference(after(before_s), standing) == 0.0);
    }
    CHECK(largest_difference(after(89'000.0 * year), standing) > 0.01);  // to the same level
}

TEST_CASE("the ledger closes in every step while the sea falls, rises and stays high",
          "[sim][sea]") {
    struct Run {
        double dt_yr;
        int coarser;  // for the time that 100 steps take
    };
    for (const double g : {0.0, 0.5}) {
        for (const auto& [dt_yr, coarser] : {Run{1000.0, 2}, Run{5000.0, 1}}) {
            lm::Config config = moving_config();
            config.map.nx /= coarser;
            config.map.ny /= coarser;
            const lm::Processes processes = every_process(g);
            World world = lm::generate_world(config);
            World fixed = world;
            fixed.sea = {};
            lm::CommandQueue commands;
            double delta_m3 = 0.0;
            double sinking_m3 = 0.0;
            const int steps = static_cast<int>(lm::whole_steps(100'000.0, dt_yr));
            for (int step = 1; step <= steps; ++step) {
                const lm::RunResult result =
                    lm::run(world, commands, config.boundary, processes, dt_yr * year, 1);
                CAPTURE(g, dt_yr, step, result.rock.residual(), result.rock_limit_m3);
                CHECK(result.rock_balances());
                delta_m3 += result.delta_m3.value();
                sinking_m3 += result.sinking_m3.value();
                if (step * dt_yr == 80'000.0) {
                    // The sea at its lowest: the balance is tried with a sea that moves. With a
                    // level of 0 the two worlds would be the same bit for bit.
                    lm::run(fixed, commands, config.boundary, processes, dt_yr * year, step);
                    CHECK(largest_difference(world.elevation(), fixed.elevation()) > 1.0);
                }
            }
            CAPTURE(g, dt_yr);
            CHECK(delta_m3 > 0.0);
            CHECK(sinking_m3 > 0.0);
        }
    }
}

TEST_CASE("a run saved while the sea falls and while it rises gives the same world as one run",
          "[sim][sea]") {
    const lm::Config config = moving_config();
    const lm::Processes processes = every_process(0.5);
    World whole = lm::generate_world(config);
    World parts = whole;
    lm::CommandQueue none;
    const auto run = [&](World& world, int steps) {
        lm::run(world, none, config.boundary, processes, 5000.0 * year, steps);
    };
    run(whole, 20);
    run(parts, 8);  // to 40 kyr: -60 m, falling
    parts = save_and_load(parts, "sea_level_falling.lmsnap");
    CHECK(parts.sea == ice_age);
    run(parts, 9);  // to 85 kyr: -60 m, rising
    parts = save_and_load(parts, "sea_level_rising.lmsnap");
    CHECK(parts.sea == ice_age);
    run(parts, 3);
    check_same(parts, whole);
}
