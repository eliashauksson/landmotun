#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/field2d.hpp"
#include "core/hash.hpp"
#include "core/ledger.hpp"
#include "core/sea_level.hpp"
#include "core/timer.hpp"
#include "core/units.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/uplift.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using lm::Command;
using lm::CommandKind;
using lm::CommandQueue;
using lm::EdgeKind;
using lm::Forcing;
using lm::World;

namespace {

// 8 x 6 cells with all edges outlets. Heights are multiples of 1/4, so that
// adding multiples of 1/16 stays exact. It has sea (the west part at -2),
// a basin below sea level that is cut off from it, and higher land.
World dyadic_world() {
    World world = flat_world(8, 6, 10.0);
    for (int j = 0; j < 6; ++j) {
        for (int i = 0; i < 8; ++i) {
            world.bedrock(i, j) = 10.0 + 0.25 * (i + 3 * j);
        }
    }
    for (int j = 1; j < 5; ++j) {
        world.bedrock(0, j) = -2.0;
        world.bedrock(1, j) = -2.0;
    }
    world.bedrock(5, 2) = -3.0;  // cut off from the sea: not base level
    return world;
}

// No process: a step only uplifts.
const lm::Processes only_uplift{no_erosion, no_creep, test_delta, no_slides};

// The number of the step (the first is 1) in which a command at command_yr
// first acts, in a run of steps of dt_yr from time 0.
int step_of_command(double command_yr, double dt_yr, int steps) {
    World world = flat_world(3, 3, 1.0);
    CommandQueue commands;
    commands.push({command_yr * year, CommandKind::set_uplift_rate, 1.0});
    for (int n = 1; n <= steps; ++n) {
        const double before = world.bedrock(1, 1);
        lm::run(world, commands, all_outlet, only_uplift, dt_yr * year, 1);
        if (world.bedrock(1, 1) != before) {
            return n;
        }
    }
    return 0;
}

}  // namespace

TEST_CASE("uplift raises every cell that is not base level by rate times time",
          "[sim][evolution]") {
    World world = dyadic_world();
    const World before = world;
    const lm::DepressionFill fill = lm::fill_depressions(before.elevation(), all_outlet);
    REQUIRE(fill.base_level(1, 2) == 1);  // sea
    REQUIRE(fill.sea(1, 2) == 1);
    REQUIRE(fill.base_level(7, 3) == 1);  // outlet
    REQUIRE(fill.base_level(5, 2) == 0);  // the cut-off basin
    REQUIRE(fill.base_level(4, 3) == 0);

    world.forcing = {0.125, 0.0};
    CommandQueue commands;
    const lm::RunResult result =
        lm::run(world, commands, all_outlet, only_uplift, 0.5 * year, 8);

    CHECK(result.steps == 8);
    CHECK(world.time_s == 4.0 * year);
    for (int j = 0; j < 6; ++j) {
        for (int i = 0; i < 8; ++i) {
            CAPTURE(i, j);
            const double rise = fill.base_level(i, j) != 0 ? 0.0 : 0.125 * 4.0;
            CHECK(world.bedrock(i, j) == before.bedrock(i, j) + rise);
            CHECK(world.sediment(i, j) == 0.0);
        }
    }
    CHECK(world.rng.state() == before.rng.state());
    // Uplift alone does not change base level.
    const lm::DepressionFill after = lm::fill_depressions(world.elevation(), all_outlet);
    for (std::size_t k = 0; k < after.base_level.size(); ++k) {
        CHECK(after.base_level.values()[k] == fill.base_level.values()[k]);
    }
    // Here every number is exact, so the ledger is too.
    CHECK(result.rock.residual() == 0.0);
    CHECK(result.rock.inputs.value() > 0.0);
    CHECK(result.rock.outputs.value() == 0.0);
    CHECK(result.rock_balances());
}

TEST_CASE("with no uplift, a step only moves time on", "[sim][evolution]") {
    World world = dyadic_world();
    world.bedrock(3, 3) = -0.0;
    const std::uint64_t before = lm::hash_field(world.bedrock);
    CommandQueue commands;
    const lm::RunResult result =
        lm::run(world, commands, all_outlet, only_uplift, 0.5 * year, 3);
    CHECK(lm::hash_field(world.bedrock) == before);
    CHECK(world.time_s == 1.5 * year);
    CHECK(result.rock.inputs.value() == 0.0);
    CHECK(result.rock_balances());
}

TEST_CASE("a run of no steps changes nothing", "[sim][evolution]") {
    World world = dyadic_world();
    world.forcing = {0.125, 0.0};
    CommandQueue commands;
    commands.push({0.0, CommandKind::set_rain, 3.0});
    const World before = world;
    const lm::RunResult result =
        lm::run(world, commands, all_outlet, only_uplift, year, 0);
    check_same(world, before);
    CHECK(commands.pending() == 1);
    CHECK(result.steps == 0);
    CHECK(result.rock_balances());
    CHECK_THROWS_AS(
        lm::run(world, commands, all_outlet, only_uplift, year, -1),
        std::invalid_argument);
}

TEST_CASE("the ledger's storage is exact where rock below 0 and sediment nearly cancel",
          "[sim][evolution]") {
    lm::Config config = large_terrain_config();
    World world = lm::generate_world(config);
    lm::Xoshiro256ss rng(8);
    for (std::size_t k = 0; k < world.bedrock.size(); ++k) {
        world.sediment.values()[k] = 900.0 * rng.uniform01();
        world.bedrock.values()[k] = -world.sediment.values()[k];
    }
    world.bedrock.values()[40'000] += 0.1;  // no multiple of the large sums' spacing
    const double left_m = world.bedrock.values()[40'000] + world.sediment.values()[40'000];
    lm::CommandQueue none;
    const lm::RunResult result =
        lm::run(world, none, config.boundary, config.processes(), 1000.0 * year, 0);
    const double dx = world.bedrock.dx();
    // Each layer's sum rounded on its own would be off by about 1e-9.
    CHECK(std::abs(result.rock.storage_start.value() - left_m * (dx * dx)) <=
          1e-14 * left_m * (dx * dx));

    // And a layer of another size is refused before anything reads past its end.
    world.sediment = lm::Field2D<double>(3, 3, dx);
    CHECK_THROWS_AS(lm::run(world, none, config.boundary, config.processes(), 1000.0 * year, 0),
                    std::invalid_argument);
}

TEST_CASE("a command acts from the step boundary nearest its time", "[sim][commands]") {
    // Steps of 0.5 yr: step n runs from (n - 1) / 2 yr.
    CHECK(step_of_command(0.0, 0.5, 8) == 1);
    CHECK(step_of_command(1.5, 0.5, 8) == 4);    // on a boundary
    CHECK(step_of_command(1.625, 0.5, 8) == 4);  // nearer 1.5
    CHECK(step_of_command(1.875, 0.5, 8) == 5);  // nearer 2.0
    CHECK(step_of_command(1.375, 0.5, 8) == 4);  // nearer 1.5, before it
    // Exactly half way: the later boundary.
    CHECK(step_of_command(1.75, 0.5, 8) == 5);
    CHECK(step_of_command(0.25, 0.5, 8) == 2);
    // Already passed: at once.
    CHECK(step_of_command(-100.0, 0.5, 8) == 1);
    // After the end of the run.
    CHECK(step_of_command(100.0, 0.5, 8) == 0);
}

TEST_CASE("time built up from inexact steps still meets a command", "[sim][commands]") {
    // A step of 0.001 yr is 31557.6 s, which is not exact in binary, and 10 000
    // of them do not add up to exactly 10 yr. (0.1 yr is a whole number of
    // seconds, so its steps add up exactly.)
    const double dt_s = 0.001 * year;
    double time_s = 0.0;
    for (int n = 0; n < 10000; ++n) {
        time_s += dt_s;
    }
    CAPTURE(time_s - 10.0 * year);
    REQUIRE(time_s < 10.0 * year);  // short, so comparing times alone would wait a step
    CHECK(step_of_command(10.0, 0.001, 10010) == 10001);
}

TEST_CASE("commands act on the forcing in order of time, then of queueing", "[sim][commands]") {
    CommandQueue commands;
    commands.push({2.0, CommandKind::set_rain, 5.0});
    commands.push({1.0, CommandKind::set_uplift_rate, 1.0});
    commands.push({1.0, CommandKind::set_uplift_rate, 2.0});
    commands.push({0.5, CommandKind::set_uplift_rate, 7.0});
    commands.push({1.0, CommandKind::set_rain, 3.0});
    commands.push({1.0, CommandKind::set_uplift_rate, 4.0});
    CHECK(commands.pending() == 6);

    Forcing forcing{0.0, 0.0};
    // A step from time 1: everything up to there is due, in order.
    CHECK(commands.apply_due(forcing, 1.0, 0.5) == 5);
    CHECK(forcing == Forcing{4.0, 3.0});
    CHECK(commands.pending() == 1);
    CHECK(commands.apply_due(forcing, 1.5, 0.5) == 0);
    CHECK(commands.apply_due(forcing, 2.0, 0.5) == 1);
    CHECK(forcing == Forcing{4.0, 5.0});
    CHECK(commands.pending() == 0);
}

TEST_CASE("commands with bad times or values are refused", "[sim][commands]") {
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    CommandQueue commands;
    for (const Command& bad : {Command{nan, CommandKind::set_rain, 1.0},
                               Command{inf, CommandKind::set_rain, 1.0},
                               Command{0.0, CommandKind::set_rain, -1.0},
                               Command{0.0, CommandKind::set_uplift_rate, -1e-9},
                               Command{0.0, CommandKind::set_uplift_rate, nan},
                               Command{0.0, CommandKind::set_uplift_rate, inf}}) {
        CHECK_THROWS_AS(commands.push(bad), std::invalid_argument);
    }
    CHECK(commands.pending() == 0);
}

TEST_CASE("advance refuses bad input and leaves the world alone", "[sim][evolution]") {
    constexpr double inf = std::numeric_limits<double>::infinity();
    const World good = dyadic_world();
    std::vector<lm::Timing> timings;
    const auto refused = [&timings](World world, const lm::BoundaryConfig& boundary, double dt_s,
                                    const lm::ErosionConfig& erosion = no_erosion) {
        const std::uint64_t before = lm::hash_field(world.bedrock);
        const std::uint64_t sediment_before = lm::hash_field(world.sediment);
        CHECK_THROWS_AS(lm::advance(world, boundary, {erosion, no_creep, test_delta, no_slides},
                                    dt_s, timings),
                        std::invalid_argument);
        CHECK(lm::hash_field(world.bedrock) == before);
        CHECK(lm::hash_field(world.sediment) == sediment_before);
        CHECK(world.time_s == 0.0);
    };
    refused(good, all_outlet, 0.0);
    refused(good, all_outlet, -1.0);
    refused(good, all_outlet, inf);
    refused(good, lm::BoundaryConfig{}, year);  // no outlet

    World world = good;
    world.forcing.uplift_m_per_yr = -1.0;
    refused(world, all_outlet, year);
    world.forcing.uplift_m_per_yr = 1e300;
    refused(world, all_outlet, 1e300);  // the rise overflows

    world = good;
    world.sediment = lm::Field2D<double>(2, 2, 100.0);
    refused(world, all_outlet, year);

    // Erosion that cannot be used. Each leaves bedrock as it was, even where the
    // refusal comes after the routing is done.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    refused(good, all_outlet, year, one_material(-1.0, 0.5, 1.0));
    refused(good, all_outlet, year, one_material(nan, 0.5, 1.0));
    refused(good, all_outlet, year, one_material(inf, 0.5, 1.0));
    refused(good, all_outlet, year, one_material(1.0, -0.1, 1.0));
    refused(good, all_outlet, year, one_material(1.0, 2.1, 1.0));
    refused(good, all_outlet, year, one_material(1.0, nan, 1.0));
    refused(good, all_outlet, 1e300, one_material(1e300, 0.5, 1.0));  // k * dt overflows
    // F overflows at the largest drainage area (up to 48 cells of 100 m x 100 m).
    refused(good, all_outlet, year, one_material(1e300, 2.0, 1.0));
    refused(good, all_outlet, year, one_material(1.0, 0.5, 1.0, -0.1));
    refused(good, all_outlet, year, one_material(1.0, 0.5, 1.0, 10.5));
    refused(good, all_outlet, year, {1.0, 0.5, 1.0});  // no sediment values
    refused(good, all_outlet, year, {1.0, 0.5, 1.0, 0.0, 1.0, 10.5});
    refused(good, all_outlet, year, {1.0, 0.5, 1.0, 0.0, -1.0, 0.0});
    refused(good, all_outlet, year, one_material(0.0, 0.5, 1.0, nan));
    // Negative sediment is refused while erosion runs, and only then.
    world = good;
    world.sediment(2, 2) = -0.5;
    refused(world, all_outlet, year, one_material(1.0, 0.5, 1.0));
    {
        std::vector<lm::Timing> unused;
        CHECK_NOTHROW(lm::advance(world, all_outlet, only_uplift, year, unused));
    }
}

TEST_CASE("the rock ledger closes on random terrain, across commands", "[sim][evolution]") {
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    const lm::DepressionFill fill =
        lm::fill_depressions(world.elevation(), config.boundary);
    std::size_t rising = 0;
    for (const auto is_base : fill.base_level.values()) {
        rising += is_base == 0 ? 1u : 0u;
    }
    REQUIRE(rising > 0);
    REQUIRE(rising < fill.base_level.size());

    CommandQueue commands;
    commands.push({20'000.0 * year, CommandKind::set_uplift_rate, 0.0033});
    commands.push({40'000.0 * year, CommandKind::set_uplift_rate, 0.0});
    const lm::RunResult result =
        lm::run(world, commands, config.boundary, only_uplift, 700.0 * year, 100);

    CAPTURE(result.rock.residual(), result.rock_limit_m3);
    CHECK(result.rock_balances());
    // Steps start at multiples of 700 yr; 20 000 and 40 000 yr are nearest
    // steps number 29 and 57 (counting from 0).
    const double dx2 = world.bedrock.dx() * world.bedrock.dx();
    const double uplifted_m = 29 * 0.001 * 700.0 + (57 - 29) * 0.0033 * 700.0;
    const double expected_m3 = static_cast<double>(rising) * uplifted_m * dx2;
    CHECK(std::abs(result.rock.inputs.value() - expected_m3) <= 1e-12 * expected_m3);
    // The limit is for rounding: far below what one cell missing one step's
    // uplift would leave.
    CHECK(result.rock_limit_m3 < 1e-6 * 0.001 * 700.0 * dx2);
}

TEST_CASE("the ledger's limit allows for every cell rounding the same way", "[sim][evolution]") {
    // On flat ground every cell rounds alike in a step, so the errors add up
    // instead of cancelling as they mostly do on terrain.
    World world = flat_world(64, 64, 1000.0);
    world.forcing = {0.0001, 0.0};  // 0.1 m a step, which is not exact in binary
    CommandQueue commands;
    const lm::RunResult result =
        lm::run(world, commands, all_outlet, only_uplift, 1000.0 * year, 1000);

    constexpr double u = std::numeric_limits<double>::epsilon() / 2.0;
    const lm::Ledger& rock = result.rock;
    const double evaluating =
        4.0 * u *
        (std::abs(rock.storage_start.value()) + std::abs(rock.inputs.value()) +
         std::abs(rock.storage_end.value()));
    CAPTURE(rock.residual(), evaluating, result.rock_limit_m3);
    // More than evaluating the ledger could explain: the part for the cells is
    // needed.
    REQUIRE(std::abs(rock.residual()) > evaluating);
    CHECK(result.rock_balances());
}

TEST_CASE("a run saved and continued gives the same world as one run", "[sim][evolution]") {
    const lm::Config config = terrain_config();
    const double dt_s = 0.001 * year;  // not exact in binary

    SECTION("no commands") {
        World whole = lm::generate_world(config);
        World first = whole;
        CommandQueue none;
        lm::run(whole, none, config.boundary, only_uplift, dt_s, 40);
        lm::run(first, none, config.boundary, only_uplift, dt_s, 17);
        World second = save_and_load(first, "evolution_split.lmsnap");
        lm::run(second, none, config.boundary, only_uplift, dt_s, 23);
        check_same(second, whole);
    }
    SECTION("commands before, at and after the split") {
        // Queued with the same pending commands, as sim/commands.hpp says.
        const Command early{0.005 * year, CommandKind::set_uplift_rate, 0.25};
        const Command rain{0.010 * year, CommandKind::set_rain, 2.5};
        const Command at_split{0.017 * year, CommandKind::set_uplift_rate, 0.5};
        const Command late{0.030 * year, CommandKind::set_uplift_rate, 0.125};

        World whole = lm::generate_world(config);
        World first = whole;
        CommandQueue all;
        for (const Command& command : {early, rain, at_split, late}) {
            all.push(command);
        }
        lm::run(whole, all, config.boundary, only_uplift, dt_s, 40);

        CommandQueue before;
        for (const Command& command : {early, rain, at_split, late}) {
            before.push(command);
        }
        lm::run(first, before, config.boundary, only_uplift, dt_s, 17);
        CHECK(before.pending() == 2);  // at_split acts from the next step
        CHECK(first.forcing == Forcing{0.25, 2.5});
        World second = save_and_load(first, "evolution_split_commands.lmsnap");
        CHECK(second.forcing == Forcing{0.25, 2.5});
        CommandQueue after;
        after.push(at_split);
        after.push(late);
        lm::run(second, after, config.boundary, only_uplift, dt_s, 23);
        check_same(second, whole);
        CHECK(whole.forcing == Forcing{0.125, 2.5});
    }
}

TEST_CASE("uplift-only steps give the heights S22 gave", "[sim][evolution]") {
    // Pinned from S22's code, before erosion existed. With no erosion, a step
    // must still give these bits.
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    CommandQueue none;
    lm::run(world, none, config.boundary, only_uplift, 700.0 * year, 5);
    CHECK(lm::hash_field(world.bedrock) == 0x8e84b0a2baf92e53ull);
}

TEST_CASE("whole_steps counts whole steps and refuses part steps", "[sim][evolution]") {
    CHECK(lm::whole_steps(0.0, 1000.0) == 0);
    CHECK(lm::whole_steps(1000.0, 1000.0) == 1);
    CHECK(lm::whole_steps(100'000.0, 1000.0) == 100);
    // 1000 / 0.1 and 0.3 / 0.1 are not exact in binary.
    CHECK(lm::whole_steps(1000.0, 0.1) == 10000);
    CHECK(lm::whole_steps(0.3, 0.1) == 3);

    CHECK_THROWS_MATCHES(
        lm::whole_steps(1500.0, 1000.0), std::invalid_argument,
        MessageMatches(ContainsSubstring("1500 years is not a whole number of steps") &&
                       ContainsSubstring("1000 years (1 step)") &&
                       ContainsSubstring("2000 years (2 steps)")));
    CHECK_THROWS_AS(lm::whole_steps(1000.001, 1000.0), std::invalid_argument);
    // Less than one step is not zero steps.
    CHECK_THROWS_AS(lm::whole_steps(1e-9, 1000.0), std::invalid_argument);
    // Half a step too many in a very long run.
    CHECK_THROWS_AS(lm::whole_steps(1e10 + 0.5, 1.0), std::invalid_argument);

    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_AS(lm::whole_steps(-1000.0, 1000.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::whole_steps(nan, 1000.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::whole_steps(inf, 1000.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::whole_steps(1000.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::whole_steps(1000.0, inf), std::invalid_argument);
    CHECK_THROWS_AS(lm::whole_steps(1e300, 1e-3), std::invalid_argument);
}

namespace {

// What every step must keep, checked against the routing of the ground before
// the step: base-level cells only rise by their uplift and, in the sea, take
// sediment; no cell is raised by erosion, lake cells only rise, and a cell that
// did erode ends at or above its base. Heights are the ground, both layers,
// within the rounding of their sum. Returns the number of cells that eroded.
std::size_t check_step(const World& before, const World& after, const lm::BoundaryConfig& boundary,
                       double rise) {
    const lm::Field2D<double> ground = before.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, boundary);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    const lm::Field2D<double> ground_after = after.elevation();
    const auto old_z = ground.values();
    const auto new_z = ground_after.values();
    const auto old_rock = before.bedrock.values();
    const auto new_rock = after.bedrock.values();
    const lm::CellRise cell_rise(rise, before.uplift_factor, fill);
    constexpr double rounding_m = 1e-9;
    std::size_t not_finite = 0;
    std::size_t base_changed = 0;
    std::size_t raised = 0;
    std::size_t lake_wrong = 0;
    std::size_t below_base = 0;
    std::size_t new_pit = 0;
    std::size_t eroded = 0;
    for (std::size_t k = 0; k < new_z.size(); ++k) {
        not_finite += std::isfinite(new_z[k]) ? 0 : 1;
        const bool rock_rose = new_rock[k] == old_rock[k] + cell_rise(k);
        const double old_sediment = before.sediment.values()[k];
        const double new_sediment = after.sediment.values()[k];
        if (fill.base_level.values()[k] != 0) {
            const bool sea = fill.sea.values()[k] != 0;
            base_changed += rock_rose && (sea ? new_sediment >= old_sediment
                                              : new_sediment == old_sediment)
                                ? 0
                                : 1;
            continue;
        }
        const double up = old_z[k] + cell_rise(k);
        if (fill.lake_depth.values()[k] > 0.0) {
            lake_wrong += rock_rose && new_sediment >= old_sediment ? 0 : 1;
            continue;
        }
        raised += new_z[k] > up + rounding_m ? 1 : 0;
        const std::uint32_t r = routing.receiver.values()[k];
        const bool wet = fill.base_level.values()[r] != 0 || fill.lake_depth.values()[r] > 0.0;
        const double b = wet ? fill.filled.values()[r] : new_z[r];
        if (new_z[k] < up - rounding_m) {
            ++eroded;
            below_base += new_z[k] < b - rounding_m ? 1 : 0;
        }
        if (!wet) {
            // Not lower than its dry receiver, unless it was not above it.
            new_pit += (new_z[k] < new_z[r] - rounding_m && up > old_z[r] + cell_rise(r)) ? 1 : 0;
        }
    }
    CHECK(not_finite == 0);
    CHECK(base_changed == 0);
    CHECK(raised == 0);
    CHECK(lake_wrong == 0);
    CHECK(below_base == 0);
    CHECK(new_pit == 0);
    return eroded;
}

}  // namespace

TEST_CASE("a channel of dry cells erodes down its stack, by hand", "[sim][erosion]") {
    // Heights 100, 110, ..., 140 along each row, west edge an outlet: every
    // cell drains west. F = 1.
    SECTION("no uplift") {
        World world = profile_world({100, 110, 120, 130, 140});
        const lm::StepReport report = step_once(world, west_outlet, mean_erosion);
        // 110 -> (110 + 100) / 2, then each cell against its receiver's new height.
        CHECK(middle_row(world) == std::vector<double>{100, 105, 112.5, 121.25, 130.625});
        CHECK(report.eroded_cells == 12);  // 4 cells in each of 3 rows
        CHECK(report.clamped_cells == 0);
        CHECK(report.uplift_m3 == 0.0);
        // 3 rows of (5 + 7.5 + 8.75 + 9.375) m, times dx2.
        CHECK(report.delivered_m3 == 3 * (5.0 + 7.5 + 8.75 + 9.375) * 1e4);
    }
    SECTION("with uplift, which comes first") {
        World world = profile_world({100, 110, 120, 130, 140});
        world.forcing.uplift_m_per_yr = 2.0;
        step_once(world, west_outlet, mean_erosion);
        // Uplifted to 112, 122, 132, 142, then (112 + 100) / 2 and so on.
        CHECK(middle_row(world) == std::vector<double>{100, 106, 114, 123, 132.5});
    }
    SECTION("the area counts: m = 1") {
        // The water of the cells east of cell i passes through it, so with itself
        // A = (5 - i) * 1e4 m^2. k = 2^-8 makes F = k * A / dx = 0.390625 * (5 - i),
        // exactly.
        World world = profile_world({100, 110, 120, 130, 140});
        step_once(world, west_outlet, one_material(0.00390625, 1.0, 1.0));
        std::vector<double> expected{100.0};
        for (int i = 1; i < 5; ++i) {
            const double f = 0.390625 * (5 - i);
            expected.push_back((100.0 + 10.0 * i + f * expected.back()) / (1.0 + f));
        }
        const std::vector<double> got = middle_row(world);
        for (std::size_t i = 0; i < 5; ++i) {
            CAPTURE(i);
            CHECK(got[i] == expected[i]);
        }
        // Not the same as with m = 0, which has F = 1 in every cell.
        CHECK(got[4] != 130.625);
    }
    SECTION("a diagonal step is longer by the square root of 2") {
        // A 2 x 2 map with the west edge, i = 0, an outlet. Cell (1, 1) has two
        // straight neighbours at 50 m (a drop of 10 m, slope 0.1) and the outlet
        // (0, 0) at 0 m diagonally: 60 m over 141 m, so it drains diagonally.
        World world = flat_world(2, 2, 0.0);
        world.bedrock(0, 0) = 0.0;
        world.bedrock(0, 1) = 50.0;
        world.bedrock(1, 0) = 50.0;
        world.bedrock(1, 1) = 60.0;
        world.forcing = {0.0, 1.0};
        step_once(world, west_outlet, mean_erosion);
        // (1, 0) drains straight to (0, 0): F = 1, so halfway.
        CHECK(world.bedrock(1, 0) == 25.0);
        // (1, 1): the distance is sqrt(2) * 100 m, so F = 100 / (sqrt(2) * 100).
        const double f = 100.0 / (std::sqrt(2.0) * 100.0);
        CHECK(world.bedrock(1, 1) == (60.0 + f * 0.0) / (1.0 + f));
    }
}

TEST_CASE("lake cells do not erode and a river stops at the water surface", "[sim][erosion]") {
    // The outlet cell at the west, 130 m, is the lowest way out of a basin at
    // 100 m, so the lake stands at 130 m. A river at 140 and 180 m runs into it.
    World world = profile_world({130, 100, 100, 140, 180});
    const lm::DepressionFill before = lm::fill_depressions(world.elevation(), west_outlet);
    REQUIRE(before.lake_depth(1, 1) == 30.0);
    REQUIRE(before.lake_depth(2, 1) == 30.0);
    REQUIRE(before.lake_depth(3, 1) == 0.0);

    step_once(world, west_outlet, mean_erosion);
    // The lake cells and the outlet stay. The cell at the mouth falls to halfway
    // to the water surface, 130 m, not to the lake bed at 100 m; the next to its
    // receiver's new height.
    CHECK(middle_row(world) == std::vector<double>{130, 100, 100, 135, 157.5});
    // What the river took, 5 and 22.5 m from the two cells of a row, stays in the
    // lake (S30): of its 60 m of room in a row, 27.5 m, each cell the same share.
    CHECK(world.elevation()(1, 1) == Approx(100.0 + 27.5 / 60.0 * 30.0).epsilon(1e-14));
    CHECK(world.elevation()(2, 1) == world.elevation()(1, 1));

    // With uplift the lake cells rise like any other cell, since nothing erodes
    // them, and the outlet does not.
    World uplifted = profile_world({130, 100, 100, 140, 180});
    uplifted.forcing.uplift_m_per_yr = 2.0;
    step_once(uplifted, west_outlet, mean_erosion);
    CHECK(middle_row(uplifted) == std::vector<double>{130, 102, 102, 136, 159});
    // The lake's level stays at the outlet's 130 m, so its room is 28 m a cell,
    // and the river's 6 + 23 m fill 29 of the 56 m of a row.
    CHECK(uplifted.elevation()(1, 1) == Approx(102.0 + 29.0 / 56.0 * 28.0).epsilon(1e-14));
}

TEST_CASE("a spill erodes, and the lake follows one step late", "[sim][erosion]") {
    // Basin at 90 m (and a bank at 100 m) behind a ridge, the spill, at 120 m;
    // west of it the ground falls to the outlet cell at 50 m.
    World world = profile_world({50, 80, 120, 90, 90, 100, 130, 160, 200});
    const lm::DepressionFill start = lm::fill_depressions(world.elevation(), west_outlet);
    REQUIRE(start.filled(3, 1) == 120.0);
    REQUIRE(start.lake_depth(5, 1) == 20.0);  // the bank is under water
    REQUIRE(start.lake_depth(6, 1) == 0.0);

    step_once(world, west_outlet, mean_erosion);
    // The spill, dry, erodes with the dry channel below it. The lake cells do
    // not. The cell at the mouth, 130 m, falls towards the water surface. What
    // the three cells upstream lost, 5 + 17.5 + 28.75 m in a row, stays in the
    // lake (S30), which has 30 + 30 + 20 m of room in a row.
    CHECK(middle_row(world) ==
          std::vector<double>{50, 65, 92.5, 90, 90, 100, 125, 142.5, 171.25});
    const double share = 51.25 / 80.0;
    CHECK(world.elevation()(3, 1) == Approx(90.0 + share * 30.0).epsilon(1e-14));
    CHECK(world.elevation()(5, 1) == Approx(100.0 + share * 20.0).epsilon(1e-14));

    // The lake rose above its spill, which the same step lowered to 92.5 m, so
    // there is no lake at the next fill, and the lake's ground now erodes. The
    // old lake bed is bedrock under sediment: the sediment goes first.
    const lm::DepressionFill second = lm::fill_depressions(world.elevation(), west_outlet);
    CHECK(second.filled(3, 1) == world.elevation()(3, 1));
    CHECK(second.lake_depth(3, 1) == 0.0);
    CHECK(second.lake_depth(5, 1) == 0.0);
    step_once(world, west_outlet, mean_erosion);
    CHECK(middle_row(world) == std::vector<double>{50, 57.5, 75, 90, 90, 100, 115.869140625,
                                                   129.1845703125, 150.21728515625});
    CHECK(world.sediment(3, 1) > 0.0);
}

TEST_CASE("bounds hold on random terrain over many steps", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    // F up to about 4 at the largest area: strong, and never zero in the middle.
    const lm::ErosionConfig erosion = one_material(1e-4, 0.5, 1.0);
    World world = lm::generate_world(config);
    std::size_t eroded_in_total = 0;
    for (int n = 0; n < 6; ++n) {
        const World before = world;
        const double rise = world.forcing.uplift_m_per_yr * (700.0 * year / year);
        step_once(world, config.boundary, erosion, 700.0 * year);
        eroded_in_total += check_step(before, world, config.boundary, rise);
    }
    CHECK(eroded_in_total > 1000);
}

TEST_CASE("very large steps stay finite and make no new pits", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    // k * dt = 1e6, so F reaches 5e7 at the biggest river.
    const lm::ErosionConfig erosion = one_material(1e3, 0.5, 1.0);
    World world = lm::generate_world(config);
    for (int n = 0; n < 3; ++n) {
        const World before = world;
        const double rise = world.forcing.uplift_m_per_yr * (1000.0 * year / year);
        const lm::StepReport report = step_once(world, config.boundary, erosion, 1000.0 * year);
        CHECK(std::isfinite(report.delivered_m3));
        check_step(before, world, config.boundary, rise);
    }
}

TEST_CASE("the rock ledger closes with all processes on random terrain, across commands",
          "[sim][erosion]") {
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    CommandQueue commands;
    commands.push({20'000.0 * year, CommandKind::set_uplift_rate, 0.0033});
    commands.push({40'000.0 * year, CommandKind::set_uplift_rate, 0.0});
    const lm::RunResult result =
        lm::run(world, commands, config.boundary,
                {one_material(1e-4, 0.5, 1.0), {0.5}, test_delta, {0.05, 0.1, 0.2}}, 700.0 * year,
                100);

    CAPTURE(result.rock.residual(), result.rock_limit_m3, result.rock.inputs.value(),
            result.rock.outputs.value());
    CHECK(result.rock_balances());
    CHECK(result.rock.outputs.value() > 0.0);
    CHECK(result.eroded_cells > 10000);
    CHECK(result.diffusion_out_m3.value() > 0.0);
    CHECK(result.delta_m3.value() > 0.0);
    CHECK(result.slid_cells > 1000);
    CHECK(result.slide_deposited_m3.value() > 0.0);
    CHECK(result.slide_lake_m3.value() > 0.0);
    CHECK(result.slide_out_m3.value() > 0.0);
    CHECK(result.slide_left_over_m == 0.0);
    // The outputs are what rivers, creep and slides brought out, less what the
    // sea kept.
    CHECK(result.rock.outputs.value() ==
          Catch::Approx(result.delivered_m3.value() + result.diffusion_out_m3.value() +
                        result.slide_out_m3.value() - result.delta_m3.value())
              .epsilon(1e-12));
    // The limit is still rounding only: far below what one cell's erosion
    // missing from one step would leave.
    const double dx2 = world.bedrock.dx() * world.bedrock.dx();
    CHECK(result.rock_limit_m3 < 1e-6 * 0.001 * 700.0 * dx2);
    // Every stage was timed, but the ones that only river cells (test_channels.cpp) and valley
    // floors (test_floors.cpp) need.
    std::vector<std::string> stages;
    for (const lm::Timing& timing : result.timings) {
        CAPTURE(timing.name);
        CHECK((timing.seconds > 0.0) ==
              (timing.name != "handover" && timing.name != "floors"));
        stages.push_back(timing.name);
    }
    CHECK(stages == std::vector<std::string>{"setup", "fill", "routing", "order", "drainage",
                                             "uplift", "erosion", "layers", "diffusion",
                                             "landslides", "handover", "floors", "lakes",
                                             "deltas"});
}

TEST_CASE("the ledger's limit allows for erosion rounding on flat ground", "[sim][erosion]") {
    // Heights near 1000 m, so each cell's erosion is small next to its height and
    // is rounded in the same direction in every cell and step.
    World world = profile_world({1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0});
    world.forcing = {0.0001, 1.0};  // 0.1 m a step, which is not exact in binary
    CommandQueue commands;
    const lm::RunResult result =
        lm::run(world, commands, west_outlet,
                {one_material(1e-3, 0.5, 1.0), no_creep, test_delta, no_slides}, 1000.0 * year,
                500);
    CAPTURE(result.rock.residual(), result.rock_limit_m3);
    CHECK(result.rock.outputs.value() > 0.0);
    CHECK(result.rock_balances());
}

TEST_CASE("a cell lowered but not recorded would show in the ledger", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    const double dx2 = world.bedrock.dx() * world.bedrock.dx();
    const auto storage_m3 = [dx2](const World& w) {
        lm::CompensatedSum sum;  // both layers: lakes keep sediment
        for (const double z : w.bedrock.values()) {
            sum.add(z);
        }
        for (const double thickness : w.sediment.values()) {
            sum.add(thickness);
        }
        return sum.value() * dx2;
    };
    lm::Ledger ledger;
    ledger.storage_start.add(storage_m3(world));
    std::vector<lm::Timing> timings;
    const lm::StepReport report =
        lm::advance(world, config.boundary,
                    {one_material(1e-4, 0.5, 1.0), no_creep, test_delta, no_slides}, 700.0 * year,
                    timings);
    ledger.inputs.add(report.uplift_m3);
    ledger.outputs.add(report.delivered_m3);
    ledger.outputs.add(-report.delta_m3);

    ledger.storage_end = {};
    ledger.storage_end.add(storage_m3(world));
    // As recorded, it closes: the limit of run() is the measure.
    CHECK(std::abs(ledger.residual()) < 1e-6 * dx2);

    world.bedrock(10, 10) -= 1.0;  // one metre of rock gone, and not recorded
    ledger.storage_end = {};
    ledger.storage_end.add(storage_m3(world));
    CHECK(std::abs(ledger.residual() - dx2) < 1e-6 * dx2);
}

TEST_CASE("with erosion, a run saved and continued gives the same world as one run",
          "[sim][erosion]") {
    const lm::Config config = terrain_config();
    const lm::ErosionConfig erosion = one_material(10.0, 0.5, 1.0);  // F about 0.5 at the biggest river
    const double dt_s = 0.001 * year;
    World whole = lm::generate_world(config);
    World first = whole;
    CommandQueue none;
    const lm::RunResult all = lm::run(whole, none, config.boundary,
                                      {erosion, no_creep, test_delta, no_slides}, dt_s, 40);
    REQUIRE(all.eroded_cells > 0);
    lm::run(first, none, config.boundary, {erosion, no_creep, test_delta, no_slides}, dt_s, 17);
    World second = save_and_load(first, "evolution_erosion_split.lmsnap");
    lm::run(second, none, config.boundary, {erosion, no_creep, test_delta, no_slides}, dt_s, 23);
    check_same(second, whole);
}

TEST_CASE("erosion refuses grids and numbers it cannot use", "[sim][erosion]") {
    World world = profile_world({100, 110, 120});
    const lm::Field2D<double> ground = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    lm::Field2D<double> area(3, 3, 100.0);
    area.fill(100.0);
    lm::Field2D<double> wrong(4, 3, 100.0);
    wrong.fill(100.0);
    CHECK_THROWS_AS(erode_without_deposition(world.bedrock, fill, routing, wrong, 1.0, 0.5, 1.0),
                    std::invalid_argument);
    CHECK_THROWS_AS(erode_without_deposition(world.bedrock, fill, routing, area, -1.0, 0.5, 1.0),
                    std::invalid_argument);
    CHECK_THROWS_AS(erode_without_deposition(world.bedrock, fill, routing, area, 1.0, 2.5, 1.0),
                    std::invalid_argument);
    // An area made up by the caller is used as given: with 1e6 m^2 everywhere and
    // m = 1, F = 1e-2 * 1e6 / 100 = 100 in every cell, nearly all the way down.
    area.fill(1e6);
    const lm::ErosionReport report =
        erode_without_deposition(world.bedrock, fill, routing, area, 1e-2, 1.0, 1.0);
    CHECK(report.eroded_cells == 6);
    CHECK(world.bedrock(1, 1) < 100.2);
    CHECK(world.bedrock(1, 1) > 100.0);
}

// ---------------------------------------------------------------------------
// S24: analytic checks of the n = 1 solver.

namespace {

// A straight channel for the knickpoint tests: 3 identical rows of `cells`
// cells of dx metres, west edge an outlet, water running west along each row.
// With m = 1, a made-up drainage area of 1e4 m^2 everywhere and k = 1e-4 per year,
// the speed of a knickpoint is c = k * A = 1 m/yr. The uplift is U = 0.01 m/yr, so
// the steady slope is U / c = 0.01 and the background height of cell i is
// 100 + 0.01 * dx * i. Every height is above 0 m, so no outlet becomes sea.
constexpr double knick_k = 1e-4;
constexpr double knick_area_m2 = 1e4;
constexpr double knick_m = 1.0;
constexpr double knick_c = knick_k * knick_area_m2;  // m/yr
constexpr double knick_uplift = 0.01;                // m/yr
constexpr double knick_drop_m = 10.0;                // the outlet is lowered by this

struct Knickpoint {
    lm::Field2D<double> bedrock;
    double dx = 0.0;
    double dt_yr = 0.0;

    Knickpoint(int cells, double dx_m, double dt_years)
        : bedrock(cells, 3, dx_m), dx(dx_m), dt_yr(dt_years) {
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < cells; ++i) {
                bedrock(i, j) = background(i);
            }
            bedrock(0, j) = background(0) - knick_drop_m;
        }
    }

    double background(int i) const { return 100.0 + (knick_uplift / knick_c) * dx * i; }
    double deficit(int i) const { return background(i) - bedrock(i, 1); }
    int cells() const { return bedrock.nx(); }

    // F, the same in every cell, as erode_and_deposit makes it (m = 1).
    double f() const { return knick_k * dt_yr * knick_area_m2 / dx; }

    // One step as advance makes it, with the area given: fill, route, uplift,
    // erode.
    void step() {
        const lm::Field2D<double> ground = bedrock;
        const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
        const lm::FlowRouting routing = lm::route_flow(ground, fill);
        lm::Field2D<double> area(bedrock.nx(), 3, dx);
        area.fill(knick_area_m2);
        const double rise = knick_uplift * dt_yr;
        for (std::size_t k = 0; k < bedrock.size(); ++k) {
            if (fill.base_level.values()[k] == 0) {
                bedrock.values()[k] += rise;
            }
        }
        const lm::ErosionReport report =
            erode_without_deposition(bedrock, fill, routing, area, knick_k * dt_yr, knick_m, 1.0);
        REQUIRE(report.clamped_cells == 0);
    }

    // The sum of the deficits of the cells east of the outlet, in units of the
    // drop, times dx: the length of channel that has been cut down.
    double cut_length() const {
        double sum = 0.0;
        for (int i = 1; i < cells(); ++i) {
            sum += deficit(i);
        }
        return dx * sum / knick_drop_m;
    }

    // Where the deficit crosses half the drop, by linear interpolation between
    // cell centres at x = i * dx.
    double half_height_position() const {
        for (int i = 1; i < cells(); ++i) {
            if (deficit(i) < 0.5 * knick_drop_m) {
                const double before = deficit(i - 1);
                const double after = deficit(i);
                return dx * (i - 1 + (before - 0.5 * knick_drop_m) / (before - after));
            }
        }
        return dx * cells();
    }
};

}  // namespace

TEST_CASE("a knickpoint's cut length grows by exactly k A^m dt a step, for any step and cell size",
          "[sim][erosion][analytic]") {
    // The step is linear in the deficit e = background - z: the background is
    // itself a steady solution, so
    //   e'_i = (e_i + F e'_(i-1)) / (1 + F),  with e'_0 = the drop.
    // Summing over the cells east of the outlet gives
    //   sum(e') = sum(e) + F * drop - F * e'_(last),
    // and the last term is the little that the implicit step carries to the end
    // of the channel in one step. The cut length dx * sum(e) / drop therefore grows
    // by F * dx = k A^m dt, whatever dt and dx.
    struct Case {
        double dx;
        double f;
    };
    for (const Case& test : {Case{100.0, 0.25}, Case{100.0, 1.0}, Case{100.0, 4.0},
                             Case{37.5, 0.25}, Case{37.5, 1.0}, Case{37.5, 4.0}}) {
        CAPTURE(test.dx, test.f);
        // dt from F = k dt A / dx.
        const double dt_yr = test.f * test.dx / knick_c;
        Knickpoint channel(120, test.dx, dt_yr);
        REQUIRE(channel.f() == test.f);
        const int steps = 12;
        double carried_to_end = 0.0;  // the sum of the last cell's deficits / drop
        for (int n = 0; n < steps; ++n) {
            const double before = channel.cut_length();
            channel.step();
            const double grew = channel.cut_length() - before;
            const double last = channel.deficit(channel.cells() - 1) / knick_drop_m;
            const double expected = test.f * test.dx * (1.0 - last);
            CAPTURE(n, grew, expected);
            CHECK(std::abs(grew - expected) <= 1e-9 * test.dx);
            carried_to_end += last;
            // The knickpoint is nowhere near the head, so the correction is small.
            CHECK(last < 1e-3);
        }
        // Over the whole run: c * time, less what was carried to the end.
        const double time_yr = steps * dt_yr;
        CHECK(std::abs(channel.cut_length() - (knick_c * time_yr - test.f * test.dx * carried_to_end)) <=
              1e-9 * test.dx);
    }
}

TEST_CASE("a knickpoint smears, and the error shrinks with the step and the cell size",
          "[sim][erosion][analytic]") {
    // Halve dx and dt together, so that F stays 0.5, and compare the profile at
    // the same time with the exact solution, a step moving at c: the deficit is
    // the drop for x <= c T and 0 beyond.
    constexpr double f = 0.5;
    constexpr double end_time_yr = 600.0;
    constexpr double length_m = 2400.0;
    std::vector<double> l1;
    std::vector<double> offset;
    for (int level = 0; level < 4; ++level) {
        const double dx = 100.0 / (1 << level);
        const double dt_yr = f * dx / knick_c;
        const int steps = static_cast<int>(std::lround(end_time_yr / dt_yr));
        REQUIRE(steps * dt_yr == end_time_yr);
        Knickpoint channel(static_cast<int>(length_m / dx) + 1, dx, dt_yr);
        for (int n = 0; n < steps; ++n) {
            channel.step();
        }
        double error_m2 = 0.0;
        for (int i = 1; i < channel.cells(); ++i) {
            const double exact = i * dx <= knick_c * end_time_yr ? knick_drop_m : 0.0;
            error_m2 += dx * std::abs(channel.deficit(i) - exact);
        }
        l1.push_back(error_m2);
        offset.push_back(channel.half_height_position() - knick_c * end_time_yr);
    }
    for (std::size_t level = 0; level < l1.size(); ++level) {
        CAPTURE(level, l1[level], offset[level]);
        // The half-height point is within half a cell of where the step is.
        CHECK(std::abs(offset[level]) < 0.5 * 100.0 / (1 << level));
        if (level > 0) {
            // L1 of a step is first order in the width, which grows like the
            // square root of dx: shrinks by about 1.41 per halving, not by 2. The
            // position error is first order in dx.
            CHECK(l1[level] < l1[level - 1] / 1.2);
            CHECK(std::abs(offset[level]) < std::abs(offset[level - 1]) / 1.5);
        }
    }
    for (std::size_t level = 1; level < l1.size(); ++level) {
        WARN("halving dx and dt: level " << level << " L1 " << l1[level] << " m^2 (order "
                                         << std::log2(l1[level - 1] / l1[level]) << "), crossing offset "
                                         << offset[level] << " m (order "
                                         << std::log2(std::abs(offset[level - 1] / offset[level]))
                                         << ")");
    }
}

namespace {

// How a run towards a steady surface went.
struct SteadyRun {
    bool settled = false;
    int steps = 0;
    std::vector<std::size_t> receiver_changes;  // per step, against the step before
    lm::FlowRouting routing;                    // of the ground at the start of the last step
    lm::DepressionFill fill;
    lm::Field2D<double> area_m2;
    lm::Field2D<double> before_last;            // ground at the start of the last step
};

// Steps the world with advance until it is steady, or until max_steps. Steady
// means that in the last step both (1) every cell's receiver is the same as in
// the step before and (2) every non-base cell's height moved by at most
// 4 half-spacings of doubles at its height, which allows for rounding jitter
// (the uplift is added and then eroded away again, so a cell that is steady is
// off by an ulp or so).
SteadyRun run_to_steady(World& world, const lm::BoundaryConfig& boundary,
                        const lm::ErosionConfig& erosion, double dt_s, int max_steps) {
    SteadyRun out;
    std::vector<lm::Timing> timings;
    std::vector<std::uint32_t> previous;
    for (int n = 1; n <= max_steps; ++n) {
        const lm::Field2D<double> ground = world.elevation();
        out.fill = lm::fill_depressions(ground, boundary);
        out.routing = lm::route_flow(ground, out.fill);
        out.area_m2 = lm::accumulate_drainage(out.routing, out.fill, world.forcing.rain_m_per_yr).area_m2;
        const auto receivers = out.routing.receiver.values();
        std::size_t changes = 0;
        if (!previous.empty()) {
            for (std::size_t k = 0; k < receivers.size(); ++k) {
                changes += receivers[k] != previous[k] ? 1 : 0;
            }
        }
        previous.assign(receivers.begin(), receivers.end());
        out.receiver_changes.push_back(changes);

        out.before_last = ground;
        lm::advance(world, boundary, {erosion, no_creep, test_delta, no_slides}, dt_s, timings);
        out.steps = n;

        std::size_t moved = 0;
        const lm::Field2D<double> now = world.elevation();
        for (std::size_t k = 0; k < now.size(); ++k) {
            if (out.fill.base_level.values()[k] != 0) {
                continue;
            }
            const double z = now.values()[k];
            const double was = out.before_last.values()[k];
            const double half = 0.5 * (std::nextafter(std::abs(z), 1e300) - std::abs(z));
            moved += std::abs(z - was) > 4.0 * half ? 1 : 0;
        }
        if (n > 1 && changes == 0 && moved == 0) {
            out.settled = true;
            return out;
        }
    }
    return out;
}

}  // namespace

namespace {

// The steady relation on the routing of the last step, for every non-base cell.
// A surface that is steady under the scheme satisfies, with b the cell's base and
// d its distance to the receiver,
//   k * A^m * ((z - b) / d)^n = (1 + g) * U,
// whatever the step and N: the step adds U * dt and the erosion takes it away
// again, so every cell upstream sends exactly that on (sim/erosion.hpp).
// With g > 0 the heights of the cells upstream add their rounding and movement
// through q_in, times g / N each, so the first two terms below grow by (1 + g)
// and take the largest height of the map.
// For n = 1 and g = 0 the last step reads F (z - b) = U dt + (z_old - z_new) + e (1 + F),
// where e is the rounding of the formula, and F = k dt A^m / d. The first term
// after U dt is at most 4 half-spacings of z (what the steady test allows a cell to
// move), and e at most 4 u max(|z|, |b|) (a handful of roundings). So the relation
// is off, relative to U, by at most (8 u + 4 u (1 + F)) max(|z|, |b|) / (F (z - b)),
// and for other n by n times that. Counts the cells that break it. Also the cells
// that are lake cells, did not erode in the last step, or whose z - b is not
// positive. u = 2^-53. For n != 1 the root of the Newton iteration adds
// 2 tol max(1, n) (x + U dt) / (U dt) to the allowance (tol is newton_tolerance).
// The rounding part is derived for n = 1 only (for other n the amplification is the
// effective F, G n x^(n - 1), not F); the Newton part dominates it by a wide margin,
// so for n != 1 this is a check against gross error, not a rounding proof.
struct SteadyCheck {
    std::size_t cells = 0;
    std::size_t lake = 0;
    std::size_t not_eroded = 0;
    std::size_t off = 0;
    double worst_ratio = 0.0;  // the largest |relation / U - 1| over its allowance
};

SteadyCheck check_steady(const World& world, const SteadyRun& run, const lm::ErosionConfig& erosion,
                         double dt_yr) {
    const double n = erosion.n;
    const double rise = world.forcing.uplift_m_per_yr * dt_yr;
    constexpr double u = 1.0 / 9007199254740992.0;  // 2^-53
    const double dx = world.bedrock.dx();
    const int nx = world.bedrock.nx();
    const double uplift_m_per_yr = world.forcing.uplift_m_per_yr;
    const double g = erosion.g;
    const lm::Field2D<double> ground = world.elevation();
    double largest = 0.0;
    for (const double z : ground.values()) {
        largest = std::max(largest, std::abs(z));
    }
    SteadyCheck out;
    for (std::size_t c = 0; c < world.bedrock.size(); ++c) {
        if (run.fill.base_level.values()[c] != 0) {
            continue;
        }
        ++out.cells;
        if (run.fill.lake_depth.values()[c] > 0.0) {
            ++out.lake;
            continue;
        }
        const std::size_t r = run.routing.receiver.values()[c];
        const bool wet = run.fill.base_level.values()[r] != 0 || run.fill.lake_depth.values()[r] > 0.0;
        const double b = wet ? run.fill.filled.values()[r] : ground.values()[r];
        const double z = ground.values()[c];
        out.not_eroded += z < run.before_last.values()[c] + rise ? 0 : 1;
        const bool diagonal = static_cast<int>(c) % nx != static_cast<int>(r) % nx &&
                              static_cast<int>(c) / nx != static_cast<int>(r) / nx;
        const double d = diagonal ? std::sqrt(2.0) * dx : dx;
        const double x = z - b;
        const double relation =
            erosion.k * std::pow(run.area_m2.values()[c], erosion.m) * std::pow(x / d, n);
        const double f = erosion.k * dt_yr * std::pow(run.area_m2.values()[c], erosion.m) / d;
        const double here = std::max(std::abs(z), std::abs(b));
        double allowed =
            n * (8.0 * u * (g > 0.0 ? (1.0 + g) * largest : here) + 4.0 * u * (1.0 + f) * here) /
            (f * x);
        if (n != 1.0) {
            // The root is found to within about twice the stopping step, which
            // leaves a residual of at most 2 tol max(1, n) x_up, where x_up = x + rise.
            allowed += 2.0 * lm::newton_tolerance * std::max(1.0, n) * (x + rise) / rise;
        }
        const double deviation = std::abs(relation / ((1.0 + g) * uplift_m_per_yr) - 1.0);
        out.worst_ratio = std::max(out.worst_ratio, deviation / allowed);
        out.off += (x > 0.0 && deviation <= allowed) ? 0 : 1;
    }
    return out;
}

// A small map with the terrain of terrain_config's cell size and a closed west
// edge. check_steady_case lifts it above sea level.
lm::Config steady_config() {
    lm::Config config = terrain_config();
    config.map = {.width_m = 6400.0, .nx = 32, .ny = 24};
    return config;
}

struct SteadyCase {
    double k;
    double m;
    double n;
    double dt_yr;
    double g = 0.0;
    double width_m = 6400.0;  // of the 32 x 24 cells
};

void check_steady_case(const SteadyCase& test) {
    CAPTURE(test.k, test.m, test.n, test.dt_yr, test.g, test.width_m);
    lm::Config config = steady_config();
    config.map.width_m = test.width_m;
    const lm::ErosionConfig erosion = one_material(test.k, test.m, test.n, test.g);
    World world = lm::generate_world(config);
    lift_above_sea(world);  // a sea would keep sediment, and never be steady
    const SteadyRun run =
        run_to_steady(world, config.boundary, erosion, test.dt_yr * year, 800);
    std::string changes;
    for (std::size_t n = 0; n < run.receiver_changes.size(); n += 10) {
        changes += std::to_string(run.receiver_changes[n]) + " ";
    }
    INFO("receiver changes every 10th step: " << changes);
    REQUIRE(run.settled);
    const SteadyCheck check = check_steady(world, run, erosion, test.dt_yr);
    WARN("k " << test.k << " m " << test.m << " n " << test.n << " g " << test.g << " dt "
              << test.dt_yr << " yr, width " << test.width_m << " m: steady after "
              << run.steps << " steps; receiver changes per step, every 10th: " << changes
              << "; worst deviation / allowance " << check.worst_ratio << " over " << check.cells
              << " cells");
    CHECK(check.cells > 300);
    CHECK(check.lake == 0);
    CHECK(check.not_eroded == 0);
    CHECK(check.off == 0);
}

}  // namespace

TEST_CASE("a steady surface has the slope of the slope-area law, whatever the step",
          "[sim][erosion][analytic]") {
    // Steady: K A^m S = U on every eroding cell, so S = (U / K)^(1/n) A^(-m/n) with
    // n = 1. This is the scheme's own steady state, with S = (z - b) / d and the
    // base b of S23. The check uses the routing of the last step.
    check_steady_case({1e-4, 0.5, 1.0, 10000.0});
    check_steady_case({1e-4, 0.5, 1.0, 4000.0});
    check_steady_case({1e-6, 1.0, 1.0, 10000.0});
}

TEST_CASE("with deposition a steady surface is (1 + g)^(1/n) times as steep",
          "[sim][erosion][analytic]") {
    // check_steady's relation has (1 + g) U on the right, which is that factor
    // on the slope of every cell. Two cell sizes, 200 m and 100 m.
    for (const double width_m : {6400.0, 3200.0}) {
        check_steady_case({1e-4, 0.5, 1.0, 10000.0, 1.0, width_m});
        check_steady_case({1e-4, 0.5, 2.0, 10000.0, 1.0, width_m});
    }
}

TEST_CASE("erosion steps at n = 1 give the heights S23 gave, where there is no lake",
          "[sim][erosion]") {
    // Pinned from S23's code, before n existed: 6 steps of 700 yr with k = 1e-4,
    // m = 0.5 on random terrain with a closed edge. n = 1 keeps the direct
    // formula, so these must stay the same bits. The terrain starts as its filled
    // surface, so that no lake cell exists at the start of any step: since S30
    // lakes keep sediment, and a run with lakes no longer gives S23's heights
    // (the first version of this test, with lakes, hashed 0x51cc1f5029ebd590 until
    // then). Since S32 the sea keeps sediment too, so the ground is also lifted
    // above sea level; the pin below was made on S31's code from this start,
    // which S32 must reproduce.
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    world.bedrock = lm::fill_depressions(world.elevation(), config.boundary).filled;
    lift_above_sea(world);
    CommandQueue none;
    std::size_t eroded = 0;
    for (int step = 0; step < 6; ++step) {
        REQUIRE(lm::summarise_lakes(lm::fill_depressions(world.elevation(), config.boundary))
                    .cells == 0);
        eroded += lm::run(world, none, config.boundary,
                          {one_material(1e-4, 0.5, 1.0), no_creep, test_delta, no_slides},
                          700.0 * year, 1)
                      .eroded_cells;
    }
    CAPTURE(eroded);
    CHECK(eroded > 1000);
    CHECK(lm::hash_field(world.bedrock) == 0xe0003db565ade81bull);
    CHECK(lm::hash_field(world.sediment) == 0x469543e0b542dad5ull);
}

TEST_CASE("erosion steps at n = 1 on random terrain with lakes", "[sim][erosion]") {
    // The terrain of the test above, as generated, with its lakes. S30 changed
    // what these steps give (lakes keep what reaches them), so the hash of S23,
    // 0x51cc1f5029ebd590, no longer holds; S32 changed them again (the sea keeps
    // what reaches it), and AF3 once more: nine fans of the first two steps are shut in
    // and end at their flat tops. From the same starts the other four steps give what
    // the code before AF3 gave, bit for bit. This is the pin from AF3.
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    CommandQueue none;
    const lm::RunResult result =
        lm::run(world, none, config.boundary,
                {one_material(1e-4, 0.5, 1.0), no_creep, test_delta, no_slides}, 700.0 * year, 6);
    CAPTURE(result.eroded_cells);
    CHECK(result.eroded_cells > 1000);
    CHECK(result.lake_river_m3.value() > 0.0);
    CHECK(result.shut_in_fans == 9);
    CHECK(lm::hash_field(world.bedrock) == 0x22d71e1d5a3488a1ull);
}

TEST_CASE("a steady surface follows the slope-area law at other exponents n",
          "[sim][erosion][analytic]") {
    // S = (U / (K A^m))^(1/n), so K A^m S^n = U per cell. The two cases have
    // slopes of about 0.2 and 0.003 at the headwaters (A = 4e4 m^2).
    check_steady_case({1e-4, 0.5, 2.0, 10000.0});
    check_steady_case({1e-4, 0.5, 0.5, 10000.0});
    check_steady_case({1e-3, 0.4, 1.5, 10000.0});
}

namespace {

// One dry cell, drained to an outlet at 0 m: the cell at i = 1 is at height x_up,
// the outlet at i = 0. With m = 0 and a made-up area of 1, G = k_dt / dx^n
// (dx = 100 m, a straight step). Returns the height of the cell after erode_and_deposit.
struct OneCell {
    double z = 0.0;
    lm::ErosionReport report;
    double g = 0.0;  // exactly as the solver computes it
};

OneCell erode_one_cell(double n, double g_wanted, double x_up) {
    World world = profile_world({0.0, x_up});
    const lm::Field2D<double> ground = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    lm::Field2D<double> area(2, 3, 100.0);
    area.fill(1.0);
    const double k_dt = g_wanted * std::pow(100.0, n);
    OneCell out;
    out.g = (k_dt * std::pow(1.0, 0.0)) / std::pow(100.0, n);
    out.report = erode_without_deposition(world.bedrock, fill, routing, area, k_dt, 0.0, n);
    out.z = world.bedrock(1, 1);
    return out;
}

}  // namespace

TEST_CASE("the Newton step solves x + G x^n = x_up by hand at n = 2", "[sim][erosion]") {
    // G = 0.25 and x = 2 give x_up = 2 + 0.25 * 4 = 3 exactly.
    const OneCell cell = erode_one_cell(2.0, 0.25, 3.0);
    CHECK(cell.g == 0.25);
    CHECK(std::abs(cell.z - 2.0) < 1e-11);
    CHECK(cell.report.eroded_cells == 3);  // one cell in each of 3 rows
    CHECK(cell.report.unconverged_cells == 0);
    CHECK(cell.report.bisected_cells == 0);  // convex: Newton from x_up stays inside
    CHECK(cell.report.iterations >= 3);
    CHECK(cell.report.iterations <= 3 * 10);
    // And n = 0.5: x + G sqrt(x) = x_up, with G = 1 and x = 4: x_up = 6.
    const OneCell root = erode_one_cell(0.5, 1.0, 6.0);
    CHECK(std::abs(root.z - 4.0) < 1e-11);
    CHECK(root.report.unconverged_cells == 0);
}

TEST_CASE("the Newton step converges over many decades of G and x_up", "[sim][erosion]") {
    std::size_t cases = 0;
    std::size_t bisected = 0;
    int most_iterations = 0;
    for (const double n : {0.5, 0.75, 1.5, 2.0, 3.0, 4.0}) {
        for (const double x_up : {1e-10, 1e-3, 1.0, 1e3}) {
            for (int power = -12; power <= 12; power += 3) {
                const double g_wanted = std::pow(10.0, power);
                const OneCell cell = erode_one_cell(n, g_wanted, x_up);
                CAPTURE(n, x_up, g_wanted);
                ++cases;
                // The root lies in (0, x_up], and the residual is rounding alone.
                CHECK(cell.report.unconverged_cells == 0);
                CHECK(cell.z > 0.0);
                CHECK(cell.z <= x_up);
                const double f = (cell.z + cell.g * std::pow(cell.z, n)) - x_up;
                CHECK(std::abs(f) <= 1e-9 * x_up);
                bisected += cell.report.bisected_cells;
                most_iterations =
                    std::max(most_iterations, static_cast<int>(cell.report.iterations / 3));
            }
        }
    }
    CHECK(cases == 6 * 4 * 9);
    WARN("Newton over " << cases << " cases: " << bisected / 3 << " bisected, most iterations in one cell "
                        << most_iterations);
}

TEST_CASE("the Newton step agrees with the direct formula as n approaches 1",
          "[sim][erosion]") {
    // The same step at n = 1 (direct formula) and n = 1 + 1e-9 (Newton): the heights
    // differ by about 1e-9 * ln(x) * x, far below 1e-5 m.
    const lm::Config config = terrain_config();
    World direct = lm::generate_world(config);
    World newton = direct;
    step_once(direct, config.boundary, one_material(1e-4, 0.5, 1.0), 700.0 * year);
    const lm::StepReport report =
        step_once(newton, config.boundary, one_material(1e-4, 0.5, 1.0 + 1e-9), 700.0 * year);
    REQUIRE(report.eroded_cells > 1000);
    CHECK(report.unconverged_cells == 0);
    double largest = 0.0;
    for (std::size_t k = 0; k < direct.bedrock.size(); ++k) {
        largest = std::max(largest, std::abs(direct.bedrock.values()[k] - newton.bedrock.values()[k]));
    }
    CHECK(largest < 1e-5);
    CHECK(largest > 0.0);  // it is a different code path
}

TEST_CASE("bounds hold at other exponents, for small and for huge steps", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    struct Case {
        double k;
        double n;
        double dt_yr;
    };
    // The first of each pair is a moderate step, the second a huge one.
    for (const Case& test : {Case{1e-4, 2.0, 700.0}, Case{1e3, 2.0, 1000.0}, Case{1e-4, 0.5, 700.0},
                             Case{1e3, 0.5, 1000.0}, Case{1e-4, 4.0, 700.0}, Case{1e3, 4.0, 1000.0}}) {
        CAPTURE(test.k, test.n, test.dt_yr);
        const lm::ErosionConfig erosion = one_material(test.k, 0.5, test.n);
        World world = lm::generate_world(config);
        std::size_t eroded = 0;
        for (int n = 0; n < 4; ++n) {
            const World before = world;
            const double rise = world.forcing.uplift_m_per_yr * test.dt_yr;
            const lm::StepReport report =
                step_once(world, config.boundary, erosion, test.dt_yr * year);
            CHECK(std::isfinite(report.delivered_m3));
            CHECK(report.unconverged_cells == 0);
            eroded += check_step(before, world, config.boundary, rise);
        }
        CHECK(eroded > 500);
    }
}

TEST_CASE("the rock ledger closes at other exponents", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    for (const double n : {0.5, 2.0, 3.0}) {
        CAPTURE(n);
        World world = lm::generate_world(config);
        CommandQueue commands;
        commands.push({10'000.0 * year, CommandKind::set_uplift_rate, 0.0033});
        const lm::RunResult result =
            lm::run(world, commands, config.boundary,
                    {one_material(1e-4, 0.5, n), no_creep, test_delta, no_slides}, 700.0 * year,
                    40);
        CAPTURE(result.rock.residual(), result.rock_limit_m3);
        CHECK(result.rock_balances());
        CHECK(result.rock.outputs.value() > 0.0);
        CHECK(result.eroded_cells > 4000);
        CHECK(result.unconverged_cells == 0);
        CHECK(result.iterations > result.eroded_cells);  // Newton ran
    }
}

TEST_CASE("with n != 1, a run saved and continued gives the same world as one run",
          "[sim][erosion]") {
    const lm::Config config = terrain_config();
    const lm::ErosionConfig erosion = one_material(10.0, 0.5, 2.0);
    const double dt_s = 0.001 * year;
    World whole = lm::generate_world(config);
    World first = whole;
    CommandQueue none;
    const lm::RunResult all = lm::run(whole, none, config.boundary,
                                      {erosion, no_creep, test_delta, no_slides}, dt_s, 30);
    REQUIRE(all.eroded_cells > 0);
    REQUIRE(all.iterations > 0);
    lm::run(first, none, config.boundary, {erosion, no_creep, test_delta, no_slides}, dt_s, 11);
    World second = save_and_load(first, "evolution_erosion_n2_split.lmsnap");
    lm::run(second, none, config.boundary, {erosion, no_creep, test_delta, no_slides}, dt_s, 19);
    check_same(second, whole);
}

TEST_CASE("n is checked, and a step that would overflow is refused whole", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    const World start = lm::generate_world(config);
    for (const double n : {0.0, 0.49, 4.01, std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(n);
        World world = start;
        // Even with no erosion (k = 0), since n comes with every config.
        CHECK_THROWS_AS(step_once(world, config.boundary, one_material(0.0, 0.5, n)), std::invalid_argument);
        CHECK_THROWS_AS(step_once(world, config.boundary, one_material(1e-4, 0.5, n)), std::invalid_argument);
        CHECK(lm::hash_field(world.bedrock) == lm::hash_field(start.bedrock));
        CHECK(world.time_s == 0.0);
    }
    // G * (2 * the largest height)^n overflows at n = 4: G is about 1e303 * 1e4 / 200^4
    // at the biggest river, the heights reach hundreds of metres.
    World world = start;
    CHECK_THROWS_WITH(step_once(world, config.boundary, one_material(1e300, 0.5, 4.0), 1000.0 * year),
                      ContainsSubstring("would overflow"));
    CHECK(lm::hash_field(world.bedrock) == lm::hash_field(start.bedrock));
    CHECK(world.time_s == 0.0);
}

TEST_CASE("water that was found at another level of the sea is not used", "[sim][evolution]") {
    const lm::Config config = terrain_config();
    const lm::Processes processes =
        everything(with_channels(one_material(1e-5, 0.5, 1.0, 0.5), 2e5));
    World start = lm::generate_world(config);
    start.sea = {120.0, 80'000.0, 10'000.0, 10'000.0};
    const double dt_s = 5000.0 * year;
    const auto fill_time = [](const std::vector<lm::Timing>& timings) {
        double seconds = 0.0;
        for (const lm::Timing& timing : timings) {
            seconds += timing.name == "fill" ? timing.seconds : 0.0;
        }
        return seconds;
    };
    // The first step, from 0 to -7.5 m; one to -60 m falling; one from -120 to -60 m.
    for (const double from_yr : {0.0, 35'000.0, 80'000.0}) {
        CAPTURE(from_yr);
        start.time_s = from_yr * year;
        std::vector<lm::Timing> unused;
        const auto water_at = [&](double time_s) {
            return lm::ground_water(start.elevation(), config.boundary,
                                    lm::sea_level_at(start.sea, time_s),
                                    start.forcing.rain_m_per_yr, unused);
        };
        const lm::GroundWater before = water_at(start.time_s);
        const lm::GroundWater after = water_at(start.time_s + dt_s);
        REQUIRE_FALSE(std::ranges::equal(before.fill.sea.values(), after.fill.sea.values()));

        World alone = start;
        const lm::StepReport report =
            lm::advance(alone, config.boundary, processes, dt_s, unused);
        REQUIRE(report.delta_m3 > 0.0);

        World with_before = start;
        std::vector<lm::Timing> timings;
        lm::advance(with_before, config.boundary, processes, dt_s, timings, &before);
        check_same(with_before, alone);
        CHECK(fill_time(timings) > 0.0);  // the step found its own

        // Water of the level at the step's end is used, and gives the same.
        World with_after = start;
        timings.clear();
        lm::advance(with_after, config.boundary, processes, dt_s, timings, &after);
        check_same(with_after, alone);
        CHECK(fill_time(timings) == 0.0);
    }
}
