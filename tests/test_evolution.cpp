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
#include "core/ledger.hpp"
#include "core/units.hpp"
#include "io/snapshot.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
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
// No erosion: k = 0 leaves a step as S22 made it.
const lm::ErosionConfig no_erosion{0.0, 0.5};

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
        lm::run(world, commands, all_outlet, no_erosion, dt_yr * year, 1);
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
    const lm::RunResult result = lm::run(world, commands, all_outlet, no_erosion, 0.5 * year, 8);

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
    const lm::RunResult result = lm::run(world, commands, all_outlet, no_erosion, 0.5 * year, 3);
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
    const lm::RunResult result = lm::run(world, commands, all_outlet, no_erosion, year, 0);
    check_same(world, before);
    CHECK(commands.pending() == 1);
    CHECK(result.steps == 0);
    CHECK(result.rock_balances());
    CHECK_THROWS_AS(lm::run(world, commands, all_outlet, no_erosion, year, -1), std::invalid_argument);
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
        CHECK_THROWS_AS(lm::advance(world, boundary, erosion, dt_s, timings),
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
    refused(good, all_outlet, year, {-1.0, 0.5});
    refused(good, all_outlet, year, {nan, 0.5});
    refused(good, all_outlet, year, {inf, 0.5});
    refused(good, all_outlet, year, {1.0, -0.1});
    refused(good, all_outlet, year, {1.0, 2.1});
    refused(good, all_outlet, year, {1.0, nan});
    refused(good, all_outlet, 1e300, {1e300, 0.5});  // k * dt overflows
    // F overflows at the largest drainage area (up to 48 cells of 100 m x 100 m).
    refused(good, all_outlet, year, {1e300, 2.0});
    // Sediment is refused while erosion runs, and only then.
    world = good;
    world.sediment(2, 2) = 0.5;
    refused(world, all_outlet, year, {1.0, 0.5});
    {
        std::vector<lm::Timing> unused;
        CHECK_NOTHROW(lm::advance(world, all_outlet, no_erosion, year, unused));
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
        lm::run(world, commands, config.boundary, no_erosion, 700.0 * year, 100);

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
    const lm::RunResult result = lm::run(world, commands, all_outlet, no_erosion, 1000.0 * year, 1000);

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
        lm::run(whole, none, config.boundary, no_erosion, dt_s, 40);
        lm::run(first, none, config.boundary, no_erosion, dt_s, 17);
        World second = save_and_load(first, "evolution_split.lmsnap");
        lm::run(second, none, config.boundary, no_erosion, dt_s, 23);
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
        lm::run(whole, all, config.boundary, no_erosion, dt_s, 40);

        CommandQueue before;
        for (const Command& command : {early, rain, at_split, late}) {
            before.push(command);
        }
        lm::run(first, before, config.boundary, no_erosion, dt_s, 17);
        CHECK(before.pending() == 2);  // at_split acts from the next step
        CHECK(first.forcing == Forcing{0.25, 2.5});
        World second = save_and_load(first, "evolution_split_commands.lmsnap");
        CHECK(second.forcing == Forcing{0.25, 2.5});
        CommandQueue after;
        after.push(at_split);
        after.push(late);
        lm::run(second, after, config.boundary, no_erosion, dt_s, 23);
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
    lm::run(world, none, config.boundary, no_erosion, 700.0 * year, 5);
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

// West edge an outlet, the rest closed.
const lm::BoundaryConfig west_outlet{EdgeKind::outlet, EdgeKind::closed, EdgeKind::closed,
                                     EdgeKind::closed};

// Every row is the same profile along i, so water runs west along each row.
// dx = 100 m, 3 rows.
World profile_world(const std::vector<double>& profile) {
    World world = flat_world(static_cast<int>(profile.size()), 3, 0.0);
    for (int j = 0; j < 3; ++j) {
        for (std::size_t i = 0; i < profile.size(); ++i) {
            world.bedrock(static_cast<int>(i), j) = profile[i];
        }
    }
    world.forcing = {0.0, 1.0};
    return world;
}

// The heights of the middle row.
std::vector<double> middle_row(const World& world) {
    std::vector<double> row;
    for (int i = 0; i < world.bedrock.nx(); ++i) {
        row.push_back(world.bedrock(i, 1));
    }
    return row;
}

// One step of dt_s = 1 year (so dt_s / seconds_per_year is exactly 1). With
// m = 0 and k = dx, F = k * dt / dx = 1 in every cell, and a new height is the
// mean of the uplifted height and the base: exact for the dyadic heights used.
const lm::ErosionConfig mean_erosion{100.0, 0.0};

lm::StepReport step_once(World& world, const lm::BoundaryConfig& boundary,
                         const lm::ErosionConfig& erosion, double dt_s = year) {
    std::vector<lm::Timing> timings;
    return lm::advance(world, boundary, erosion, dt_s, timings);
}

// What every step must keep, checked against the routing of the ground before
// the step: base-level cells do not change, no cell is raised by erosion, lake
// cells only rise, and a cell that did erode ends at or above its base. Returns
// the number of cells that eroded.
std::size_t check_step(const World& before, const World& after, const lm::BoundaryConfig& boundary,
                       double rise) {
    const lm::Field2D<double> ground = before.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, boundary);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    const auto old_z = before.bedrock.values();
    const auto new_z = after.bedrock.values();
    std::size_t not_finite = 0;
    std::size_t base_changed = 0;
    std::size_t raised = 0;
    std::size_t lake_wrong = 0;
    std::size_t below_base = 0;
    std::size_t new_pit = 0;
    std::size_t eroded = 0;
    for (std::size_t k = 0; k < new_z.size(); ++k) {
        not_finite += std::isfinite(new_z[k]) ? 0 : 1;
        if (fill.base_level.values()[k] != 0) {
            base_changed += new_z[k] != old_z[k] ? 1 : 0;
            continue;
        }
        const double up = old_z[k] + rise;
        raised += new_z[k] > up ? 1 : 0;
        if (fill.lake_depth.values()[k] > 0.0) {
            lake_wrong += new_z[k] != up ? 1 : 0;
            continue;
        }
        const std::uint32_t r = routing.receiver.values()[k];
        const bool wet = fill.base_level.values()[r] != 0 || fill.lake_depth.values()[r] > 0.0;
        const double b = wet ? fill.filled.values()[r] : new_z[r];
        if (new_z[k] != up) {
            ++eroded;
            below_base += new_z[k] < b ? 1 : 0;
        }
        if (!wet) {
            // Not lower than its dry receiver, unless it was not above it.
            new_pit += (new_z[k] < new_z[r] && up > old_z[r] + rise) ? 1 : 0;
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
        CHECK(report.erosion_m3 == 3 * (5.0 + 7.5 + 8.75 + 9.375) * 1e4);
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
        step_once(world, west_outlet, {0.00390625, 1.0});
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

    // With uplift the lake cells rise like any other cell, since nothing erodes
    // them, and the outlet does not.
    World uplifted = profile_world({130, 100, 100, 140, 180});
    uplifted.forcing.uplift_m_per_yr = 2.0;
    step_once(uplifted, west_outlet, mean_erosion);
    CHECK(middle_row(uplifted) == std::vector<double>{130, 102, 102, 136, 159});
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
    // not. The cell at the mouth, 130 m, falls towards the water surface.
    CHECK(middle_row(world) ==
          std::vector<double>{50, 65, 92.5, 90, 90, 100, 125, 142.5, 171.25});

    // Next step the lake's level is the spill's new height: lower, and the bank
    // at 100 m is dry. It now drains to the lake at 92.5 m, which it erodes
    // towards, while the lake cells again do not erode.
    const lm::DepressionFill second = lm::fill_depressions(world.elevation(), west_outlet);
    CHECK(second.filled(3, 1) == 92.5);
    CHECK(second.lake_depth(3, 1) == 2.5);
    CHECK(second.lake_depth(5, 1) == 0.0);
    step_once(world, west_outlet, mean_erosion);
    CHECK(middle_row(world) == std::vector<double>{50, 57.5, 75, 90, 90, 96.25, 110.625, 126.5625,
                                                   148.90625});
}

TEST_CASE("bounds hold on random terrain over many steps", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    // F up to about 4 at the largest area: strong, and never zero in the middle.
    const lm::ErosionConfig erosion{1e-4, 0.5};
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
    const lm::ErosionConfig erosion{1e3, 0.5};
    World world = lm::generate_world(config);
    for (int n = 0; n < 3; ++n) {
        const World before = world;
        const double rise = world.forcing.uplift_m_per_yr * (1000.0 * year / year);
        const lm::StepReport report = step_once(world, config.boundary, erosion, 1000.0 * year);
        CHECK(std::isfinite(report.erosion_m3));
        check_step(before, world, config.boundary, rise);
    }
}

TEST_CASE("the rock ledger closes with erosion on random terrain, across commands",
          "[sim][erosion]") {
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    CommandQueue commands;
    commands.push({20'000.0 * year, CommandKind::set_uplift_rate, 0.0033});
    commands.push({40'000.0 * year, CommandKind::set_uplift_rate, 0.0});
    const lm::RunResult result =
        lm::run(world, commands, config.boundary, {1e-4, 0.5}, 700.0 * year, 100);

    CAPTURE(result.rock.residual(), result.rock_limit_m3, result.rock.inputs.value(),
            result.rock.outputs.value());
    CHECK(result.rock_balances());
    CHECK(result.rock.outputs.value() > 0.0);
    CHECK(result.eroded_cells > 10000);
    // The limit is still rounding only: far below what one cell's erosion
    // missing from one step would leave.
    const double dx2 = world.bedrock.dx() * world.bedrock.dx();
    CHECK(result.rock_limit_m3 < 1e-6 * 0.001 * 700.0 * dx2);
    // All five stages were timed.
    for (const lm::Timing& timing : result.timings) {
        CAPTURE(timing.name);
        CHECK(timing.seconds > 0.0);
    }
}

TEST_CASE("the ledger's limit allows for erosion rounding on flat ground", "[sim][erosion]") {
    // Heights near 1000 m, so each cell's erosion is small next to its height and
    // is rounded in the same direction in every cell and step.
    World world = profile_world({1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0});
    world.forcing = {0.0001, 1.0};  // 0.1 m a step, which is not exact in binary
    CommandQueue commands;
    const lm::RunResult result =
        lm::run(world, commands, west_outlet, {1e-3, 0.5}, 1000.0 * year, 500);
    CAPTURE(result.rock.residual(), result.rock_limit_m3);
    CHECK(result.rock.outputs.value() > 0.0);
    CHECK(result.rock_balances());
}

TEST_CASE("a cell lowered but not recorded would show in the ledger", "[sim][erosion]") {
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    const double dx2 = world.bedrock.dx() * world.bedrock.dx();
    const auto storage_m3 = [dx2](const World& w) {
        lm::CompensatedSum sum;
        for (const double z : w.bedrock.values()) {
            sum.add(z);
        }
        return sum.value() * dx2;
    };
    lm::Ledger ledger;
    ledger.storage_start.add(storage_m3(world));
    std::vector<lm::Timing> timings;
    const lm::StepReport report =
        lm::advance(world, config.boundary, {1e-4, 0.5}, 700.0 * year, timings);
    ledger.inputs.add(report.uplift_m3);
    ledger.outputs.add(report.erosion_m3);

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
    const lm::ErosionConfig erosion{10.0, 0.5};  // F about 0.5 at the biggest river
    const double dt_s = 0.001 * year;
    World whole = lm::generate_world(config);
    World first = whole;
    CommandQueue none;
    const lm::RunResult all = lm::run(whole, none, config.boundary, erosion, dt_s, 40);
    REQUIRE(all.eroded_cells > 0);
    lm::run(first, none, config.boundary, erosion, dt_s, 17);
    World second = save_and_load(first, "evolution_erosion_split.lmsnap");
    lm::run(second, none, config.boundary, erosion, dt_s, 23);
    check_same(second, whole);
}

TEST_CASE("erode_stream_power refuses grids and numbers it cannot use", "[sim][erosion]") {
    World world = profile_world({100, 110, 120});
    const lm::Field2D<double> ground = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    lm::Field2D<double> area(3, 3, 100.0);
    area.fill(100.0);
    lm::Field2D<double> wrong(4, 3, 100.0);
    wrong.fill(100.0);
    CHECK_THROWS_AS(lm::erode_stream_power(world.bedrock, fill, routing, wrong, 1.0, 0.5),
                    std::invalid_argument);
    CHECK_THROWS_AS(lm::erode_stream_power(world.bedrock, fill, routing, area, -1.0, 0.5),
                    std::invalid_argument);
    CHECK_THROWS_AS(lm::erode_stream_power(world.bedrock, fill, routing, area, 1.0, 2.5),
                    std::invalid_argument);
    // An area made up by the caller is used as given: with 1e6 m^2 everywhere and
    // m = 1, F = 1e-2 * 1e6 / 100 = 100 in every cell, nearly all the way down.
    area.fill(1e6);
    const lm::ErosionReport report =
        lm::erode_stream_power(world.bedrock, fill, routing, area, 1e-2, 1.0);
    CHECK(report.eroded_cells == 6);
    CHECK(world.bedrock(1, 1) < 100.2);
    CHECK(world.bedrock(1, 1) > 100.0);
}
