#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/field2d.hpp"
#include "core/hash.hpp"
#include "core/units.hpp"
#include "io/snapshot.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using lm::Command;
using lm::CommandKind;
using lm::CommandQueue;
using lm::EdgeKind;
using lm::Forcing;
using lm::World;

namespace {

namespace fs = std::filesystem;

constexpr double year = lm::seconds_per_year;

const lm::BoundaryConfig all_outlet{EdgeKind::outlet, EdgeKind::outlet, EdgeKind::outlet,
                                    EdgeKind::outlet};
const lm::BoundaryConfig west_closed{EdgeKind::closed, EdgeKind::outlet, EdgeKind::outlet,
                                     EdgeKind::outlet};

// A flat world at a given height with nothing happening to it.
World flat_world(int nx, int ny, double z) {
    World world;
    world.bedrock = lm::Field2D<double>(nx, ny, 100.0);
    world.bedrock.fill(z);
    world.sediment = lm::Field2D<double>(nx, ny, 100.0);
    world.rng = lm::make_world_rng(1);
    return world;
}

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

// Random terrain with sea, lakes and closed ground.
lm::Config terrain_config() {
    lm::Config config;
    config.map = {.width_m = 12800.0, .nx = 64, .ny = 48};
    config.terrain = {.seed = 7,
                      .base_wavelength_m = 6400.0,
                      .relief_m = 800.0,
                      .octaves = 5,
                      .lacunarity = 2.0,
                      .gain = 0.5};
    config.boundary = west_closed;
    config.climate.rain_m_per_yr = 1.0;
    config.uplift.rate_m_per_yr = 0.001;
    return config;
}

// The number of the step (the first is 1) in which a command at command_yr
// first acts, in a run of steps of dt_yr from time 0.
int step_of_command(double command_yr, double dt_yr, int steps) {
    World world = flat_world(3, 3, 1.0);
    CommandQueue commands;
    commands.push({command_yr * year, CommandKind::set_uplift_rate, 1.0});
    for (int n = 1; n <= steps; ++n) {
        const double before = world.bedrock(1, 1);
        lm::run(world, commands, all_outlet, dt_yr * year, 1);
        if (world.bedrock(1, 1) != before) {
            return n;
        }
    }
    return 0;
}

void check_same(const World& a, const World& b) {
    CHECK(lm::hash_field(a.bedrock) == lm::hash_field(b.bedrock));
    CHECK(lm::hash_field(a.sediment) == lm::hash_field(b.sediment));
    CHECK(a.time_s == b.time_s);
    CHECK(a.forcing == b.forcing);
    CHECK(a.rng.state() == b.rng.state());
}

World save_and_load(const World& world, const std::string& name) {
    const fs::path path = fs::path(LM_TEST_TMP_DIR) / name;
    lm::write_snapshot(path, lm::to_snapshot(world, ""));
    const lm::LoadedWorld loaded =
        lm::world_from_snapshot(lm::read_snapshot(path), {99.0, 99.0});
    CHECK_FALSE(loaded.forcing_from_fallback);
    return loaded.world;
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
    const lm::RunResult result = lm::run(world, commands, all_outlet, 0.5 * year, 8);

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
    const lm::RunResult result = lm::run(world, commands, all_outlet, 0.5 * year, 3);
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
    const lm::RunResult result = lm::run(world, commands, all_outlet, year, 0);
    check_same(world, before);
    CHECK(commands.pending() == 1);
    CHECK(result.steps == 0);
    CHECK(result.rock_balances());
    CHECK_THROWS_AS(lm::run(world, commands, all_outlet, year, -1), std::invalid_argument);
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
    const auto refused = [&timings](World world, const lm::BoundaryConfig& boundary,
                                    double dt_s) {
        const std::uint64_t before = lm::hash_field(world.bedrock);
        CHECK_THROWS_AS(lm::advance(world, boundary, dt_s, timings), std::invalid_argument);
        CHECK(lm::hash_field(world.bedrock) == before);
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
        lm::run(world, commands, config.boundary, 700.0 * year, 100);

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
    const lm::RunResult result = lm::run(world, commands, all_outlet, 1000.0 * year, 1000);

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
        lm::run(whole, none, config.boundary, dt_s, 40);
        lm::run(first, none, config.boundary, dt_s, 17);
        World second = save_and_load(first, "evolution_split.lmsnap");
        lm::run(second, none, config.boundary, dt_s, 23);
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
        lm::run(whole, all, config.boundary, dt_s, 40);

        CommandQueue before;
        for (const Command& command : {early, rain, at_split, late}) {
            before.push(command);
        }
        lm::run(first, before, config.boundary, dt_s, 17);
        CHECK(before.pending() == 2);  // at_split acts from the next step
        CHECK(first.forcing == Forcing{0.25, 2.5});
        World second = save_and_load(first, "evolution_split_commands.lmsnap");
        CHECK(second.forcing == Forcing{0.25, 2.5});
        CommandQueue after;
        after.push(at_split);
        after.push(late);
        lm::run(second, after, config.boundary, dt_s, 23);
        check_same(second, whole);
        CHECK(whole.forcing == Forcing{0.125, 2.5});
    }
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
