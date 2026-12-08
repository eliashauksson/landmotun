#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/hash.hpp"
#include "core/units.hpp"
#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "same_world.hpp"
#include "session/map_data.hpp"
#include "session/sim_thread.hpp"
#include "sim/commands.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"

using Catch::Matchers::ContainsSubstring;
using lm::CommandKind;
using lm::SimThread;
using lm::SimUpdate;
using lm::World;

namespace {

namespace fs = std::filesystem;

const fs::path check_config_path = LM_SOURCE_DIR "/configs/check-64.toml";

lm::Config check_config() { return lm::load_config(check_config_path); }

// Everything the worker handed over: the latest of each.
struct Seen {
    std::optional<lm::Picture> picture;
    std::optional<lm::NewMap> new_map;
    std::vector<std::string> errors;
    lm::SimStatus status;

    void take(SimThread& sim) {
        SimUpdate update = sim.poll();
        if (update.picture) {
            picture = std::move(update.picture);
        }
        if (update.new_map) {
            new_map = std::move(update.new_map);
        }
        if (update.error) {
            errors.push_back(std::move(*update.error));
        }
        status = update.status;
    }
};

// Polls until done says so. Fails the test rather than hang; the limit allows
// for a loaded machine under a sanitizer.
template <typename Done>
void poll_until(SimThread& sim, Seen& seen, Done done) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    for (;;) {
        seen.take(sim);
        if (done()) {
            return;
        }
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
}

void wait_idle(SimThread& sim, Seen& seen) {
    poll_until(sim, seen, [&] { return seen.status.idle; });
}

// The world of config after this many steps, by lm::run alone.
World run_alone(const lm::Config& config, std::int64_t steps, lm::CommandQueue commands = {}) {
    World world = lm::generate_world(config);
    const lm::RunSettings settings = lm::run_settings(config);
    lm::run(world, commands, settings.boundary, settings.erosion, settings.hillslope,
            settings.delta, settings.landslides, settings.dt_s,
            steps);
    return world;
}

std::string file_bytes(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE("sim thread: a run through the handover is lmcli run bit for bit", "[session]") {
    const lm::Config config = check_config();
    const lm::RunSettings settings = lm::run_settings(config);
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    for (int k = 0; k < 3; ++k) {
        sim.step(settings);
    }
    Seen seen;
    wait_idle(sim, seen);
    REQUIRE(seen.status.steps == 3);
    REQUIRE(seen.picture->steps == 3);

    sim.play(settings);
    poll_until(sim, seen, [&] { return seen.status.steps >= 8; });
    sim.pause();
    wait_idle(sim, seen);
    sim.step(settings);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    const std::int64_t steps = seen.status.steps;
    REQUIRE(steps >= 9);
    REQUIRE(seen.picture->steps == steps);
    check_same(seen.picture->map.world, run_alone(config, steps));

    // And the same file as the program itself writes.
    const fs::path ours = fs::path(LM_TEST_TMP_DIR) / "session-handover.lmsnap";
    const fs::path theirs = fs::path(LM_TEST_TMP_DIR) / "session-lmcli.lmsnap";
    lm::write_snapshot(ours, lm::to_snapshot(seen.picture->map.world,
                                             seen.picture->map.config_text));
    const std::string command =
        std::string("\"") + LM_LMCLI + "\" run \"" + check_config_path.string() + "\" --years " +
        lm::toml_float(static_cast<double>(steps) * config.time.dt_yr) + " --save \"" +
        theirs.string() + "\" > /dev/null";
    REQUIRE(std::system(command.c_str()) == 0);
    REQUIRE(file_bytes(ours) == file_bytes(theirs));
}

// The worker keeps a picture's water for the next step. It must not outlast the
// edges or the world it was computed for.
TEST_CASE("sim thread: kept water is not used for other edges", "[session]") {
    const lm::Config config = check_config();
    lm::Config closed = config;
    closed.boundary.east = lm::EdgeKind::closed;
    closed.boundary.north = lm::EdgeKind::closed;
    REQUIRE_FALSE(closed.boundary == config.boundary);
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    Seen seen;
    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);  // the picture's water is now kept, with config's edges
    sim.step(lm::run_settings(closed));
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());

    World expected = run_alone(config, 1);
    const lm::RunSettings settings = lm::run_settings(closed);
    lm::CommandQueue commands;
    lm::run(expected, commands, settings.boundary, settings.erosion, settings.hillslope,
            settings.delta, settings.landslides,
            settings.dt_s, 1);
    check_same(seen.picture->map.world, expected);
}

TEST_CASE("sim thread: kept water is not used for an adopted world", "[session]") {
    const lm::Config config = check_config();
    lm::Config other = config;
    other.terrain.seed += 1;
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    Seen seen;
    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);
    sim.adopt(lm::generate_world(other));  // the same grid and edges
    sim.step(lm::run_settings(other));
    poll_until(sim, seen, [&] { return seen.status.idle && seen.status.steps == 1; });
    REQUIRE(seen.errors.empty());
    check_same(seen.picture->map.world, run_alone(other, 1));
}

// A picture shares its water with the worker, whose next step reads it.
TEST_CASE("sim thread: a picture's water is its ground's, and no step changes it", "[session]") {
    const lm::Config config = check_config();
    const lm::RunSettings settings = lm::run_settings(config);
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    Seen seen;
    sim.step(settings);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    const lm::MapData first = std::move(seen.picture->map);
    sim.step(settings);
    sim.step(settings);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    REQUIRE(seen.status.steps == 3);

    std::vector<lm::Timing> timings;
    const lm::GroundWater expected = lm::ground_water(
        first.elevation, config.boundary, first.world.forcing.rain_m_per_yr, timings);
    const lm::GroundWater& water = *first.water;
    REQUIRE(water.boundary == expected.boundary);
    REQUIRE(water.rain_m_per_yr == expected.rain_m_per_yr);
    REQUIRE(lm::hash_field(water.fill.filled) == lm::hash_field(expected.fill.filled));
    REQUIRE(lm::hash_field(water.fill.lake_depth) == lm::hash_field(expected.fill.lake_depth));
    REQUIRE(lm::hash_field(water.routing.receiver) == lm::hash_field(expected.routing.receiver));
    REQUIRE(water.routing.stack == expected.routing.stack);
    REQUIRE(lm::hash_field(water.drainage.area_m2) ==
            lm::hash_field(expected.drainage.area_m2));
    // The rest of the routing is not kept.
    REQUIRE(water.routing.surface.empty());
    REQUIRE(water.routing.donors.capacity() == 0);
    REQUIRE(water.routing.donor_start.capacity() == 0);
}

TEST_CASE("sim thread: water kept across a refused step still gives lmcli's world",
          "[session]") {
    const lm::Config config = check_config();
    lm::Config overflowing = config;
    overflowing.erosion.k = 1e305;
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    Seen seen;
    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);  // the picture's water is now kept
    sim.set_forcing_now(CommandKind::set_rain, 2.5);
    sim.step(lm::run_settings(overflowing));
    wait_idle(sim, seen);
    REQUIRE(seen.errors.size() == 1);
    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);
    REQUIRE(seen.errors.size() == 1);
    REQUIRE(seen.status.steps == 2);

    lm::CommandQueue commands;
    commands.push({config.time.dt_yr * lm::seconds_per_year, CommandKind::set_rain, 2.5});
    check_same(seen.picture->map.world, run_alone(config, 2, commands));
}

TEST_CASE("sim thread: a forcing change acts from the next step", "[session]") {
    const lm::Config config = check_config();
    const lm::RunSettings settings = lm::run_settings(config);
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    for (int k = 0; k < 4; ++k) {
        sim.step(settings);
    }
    Seen seen;
    wait_idle(sim, seen);
    sim.set_forcing_now(CommandKind::set_uplift_rate, 0.004);
    sim.set_forcing_now(CommandKind::set_rain, 2.5);
    wait_idle(sim, seen);
    REQUIRE(seen.status.pending_changes == 2);
    for (int k = 0; k < 3; ++k) {
        sim.step(settings);
    }
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    REQUIRE(seen.status.pending_changes == 0);
    REQUIRE(seen.picture->map.world.forcing.rain_m_per_yr == 2.5);

    lm::CommandQueue commands;
    commands.push({4.0 * settings.dt_s, CommandKind::set_uplift_rate, 0.004});
    commands.push({4.0 * settings.dt_s, CommandKind::set_rain, 2.5});
    check_same(seen.picture->map.world, run_alone(config, 7, commands));

    REQUIRE_THROWS_AS(sim.set_forcing_now(CommandKind::set_rain, -1.0), std::invalid_argument);
}

TEST_CASE("sim thread: pictures taken during a run are whole", "[session]") {
    const lm::Config config = check_config();
    const lm::RunSettings settings = lm::run_settings(config);
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    sim.play(settings);
    Seen seen;
    std::int64_t last = 0;
    int pictures = 0;
    poll_until(sim, seen, [&] {
        REQUIRE(seen.errors.empty());
        if (seen.picture) {
            const lm::MapData& map = seen.picture->map;
            REQUIRE(seen.picture->steps > last);
            last = seen.picture->steps;
            ++pictures;
            REQUIRE(lm::hash_field(map.elevation) == lm::hash_field(map.world.elevation()));
            REQUIRE(map.water->fill.filled.nx() == config.map.nx);
            REQUIRE(map.water->drainage.area_m2.ny() == config.map.ny);
            REQUIRE(map.water->routing.receiver.nx() == config.map.nx);
            seen.picture.reset();
        }
        return last >= 20;
    });
    REQUIRE(pictures > 1);
}

TEST_CASE("sim thread: a limited run keeps to its rate and can be stopped", "[session]") {
    const lm::RunSettings settings = lm::run_settings(check_config());
    SimThread sim;
    // An interval far beyond the clock's range. The first step is still made at
    // once.
    sim.set_max_steps_per_second(1e-300);
    sim.adopt(lm::generate_world(check_config()));
    sim.play(settings);
    Seen seen;
    poll_until(sim, seen, [&] { return seen.status.steps == 1; });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    seen.take(sim);
    REQUIRE(seen.status.steps == 1);
    sim.pause();  // wakes the worker from its long wait
    wait_idle(sim, seen);
    REQUIRE(seen.picture->steps == 1);
}

TEST_CASE("sim thread: a new map is stepped only once adopted", "[session]") {
    const lm::Config first = check_config();
    lm::Config second = first;
    second.terrain.seed += 1;
    SimThread sim;
    sim.adopt(lm::generate_world(first));
    sim.play(lm::run_settings(first));
    sim.generate(second);  // stops the run
    Seen seen;
    wait_idle(sim, seen);
    REQUIRE(seen.new_map);
    REQUIRE_FALSE(seen.status.playing);
    check_same(seen.new_map->world, lm::generate_world(second));
    check_same(seen.new_map->map.world, seen.new_map->world);

    // Not adopted: the first world runs on.
    const std::int64_t before = seen.status.steps;
    sim.step(lm::run_settings(first));
    wait_idle(sim, seen);
    check_same(seen.picture->map.world, run_alone(first, before + 1));

    sim.adopt(std::move(seen.new_map->world));
    sim.step(lm::run_settings(second));
    wait_idle(sim, seen);
    REQUIRE(seen.status.steps == 1);
    check_same(seen.picture->map.world, run_alone(second, 1));

    // Load: a saved map of the run comes back, with settings for the panel.
    const fs::path path = fs::path(LM_TEST_TMP_DIR) / "session-load.lmsnap";
    lm::write_snapshot(path, lm::to_snapshot(seen.picture->map.world,
                                             seen.picture->map.config_text));
    seen.new_map.reset();
    sim.load(path, first);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    REQUIRE(seen.new_map);
    check_same(seen.new_map->world, seen.picture->map.world);
    REQUIRE(seen.new_map->settings == second);
    REQUIRE_THAT(seen.new_map->message, ContainsSubstring("loaded"));
}

TEST_CASE("sim thread: failures are reported and the thread carries on", "[session]") {
    const lm::Config config = check_config();
    lm::Config overflowing = config;
    overflowing.erosion.k = 1e305;
    SimThread sim;
    // Without a world there is nothing to step.
    sim.play(lm::run_settings(config));
    sim.step(lm::run_settings(config));
    Seen seen;
    wait_idle(sim, seen);

    sim.adopt(lm::generate_world(config));
    sim.set_forcing_now(CommandKind::set_rain, 2.5);
    sim.play(lm::run_settings(overflowing));
    wait_idle(sim, seen);
    REQUIRE(seen.errors.size() == 1);
    REQUIRE_THAT(seen.errors[0], ContainsSubstring("Step failed"));
    REQUIRE_FALSE(seen.status.playing);
    // The refused step changed nothing: no picture, and the change still waits.
    REQUIRE(seen.status.steps == 0);
    REQUIRE_FALSE(seen.picture);
    REQUIRE(seen.status.pending_changes == 1);

    sim.load(fs::path(LM_TEST_TMP_DIR) / "session-no-such-file.lmsnap", config);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.size() == 2);
    REQUIRE_THAT(seen.errors[1], ContainsSubstring("Load failed"));
    REQUIRE_FALSE(seen.new_map);

    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);
    lm::CommandQueue commands;
    commands.push({0.0, CommandKind::set_rain, 2.5});
    check_same(seen.picture->map.world, run_alone(config, 1, commands));

    // A later refused step leaves the record of the run that made the map.
    sim.step(lm::run_settings(overflowing));
    wait_idle(sim, seen);
    REQUIRE(seen.errors.size() == 3);
    REQUIRE(seen.picture->map.config_text == lm::run_settings(config).config_text);
}

TEST_CASE("sim thread: destroying it while it plays ends the run", "[session]") {
    const lm::Config config = check_config();
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    sim.play(lm::run_settings(config));
    Seen seen;
    poll_until(sim, seen, [&] { return seen.status.steps >= 2; });
}

TEST_CASE("session: a run's config has the map's grid and edges", "[session]") {
    lm::Config config = check_config();
    lm::MapData map = lm::generate_map(config);
    lm::Config panel = config;
    panel.map = {.width_m = 5.0, .nx = 7, .ny = 9};
    panel.boundary.west = lm::EdgeKind::closed;
    panel.erosion.k *= 2.0;
    lm::Config run = lm::run_config(panel, map);
    REQUIRE(run.map == config.map);
    REQUIRE(run.boundary == config.boundary);
    REQUIRE(run.erosion == panel.erosion);

    // Without a stored config, [map] comes from the grid, with its dx exactly.
    map.config_text.clear();
    // Every dx of a config is some width over nx.
    for (const double width_m : {0.1, 1.0, 51200.0, 100000.0 / 3.0}) {
        for (const int nx : {3, 7, 1000, 4097}) {
            const double dx = width_m / nx;
            map.world.bedrock = lm::Field2D<double>(nx, 2, dx);
            run = lm::run_config(panel, map);
            REQUIRE(run.map.nx == nx);
            REQUIRE(run.map.ny == 2);
            REQUIRE(run.map.dx_m() == dx);
        }
    }
}
