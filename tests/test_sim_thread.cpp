#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef __linux__
#include <sys/resource.h>
#endif

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/hash.hpp"
#include "core/kept_blocks.hpp"
#include "core/parallel.hpp"
#include "core/units.hpp"
#include "core/view3d.hpp"
#include "detail/tile_cache.hpp"
#include "detail_maps.hpp"
#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "same_texels.hpp"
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
    lm::run(world, commands, settings.boundary, settings.processes, settings.dt_s, steps);
    return world;
}

// A run of config that is held after its first step by a limit on its rate, then changed, and
// goes on for at least three more. So the change comes between two steps.
Seen changed_after_first_step(const lm::Config& config,
                              const std::function<void(SimThread&)>& change) {
    SimThread sim;
    sim.set_max_steps_per_second(1e-300);
    sim.adopt(lm::generate_world(config));
    sim.play(lm::run_settings(config));
    Seen seen;
    poll_until(sim, seen, [&] { return seen.status.steps == 1; });
    change(sim);
    sim.set_max_steps_per_second(0.0);
    poll_until(sim, seen, [&] { return seen.status.steps >= 4; });
    sim.pause();
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    REQUIRE(seen.picture->steps == seen.status.steps);
    return seen;
}

// The world after one step of first and then this many less one of second, by lm::run alone.
World run_alone_changed(const lm::Config& first, const lm::Config& second, std::int64_t steps) {
    World world = run_alone(first, 1);
    const lm::RunSettings settings = lm::run_settings(second);
    lm::CommandQueue commands;
    lm::run(world, commands, settings.boundary, settings.processes, settings.dt_s, steps - 1);
    return world;
}

// On a place of the check map, whose cells are 800 m wide.
lm::WantedDetail camera_over(double x_m, double y_m) {
    lm::WantedDetail wanted;
    wanted.near_level = -2;
    lm::DetailCamera& seen = wanted.seen;
    seen.camera.target = {x_m, y_m, 60.0};
    seen.camera.azimuth_deg = 20.0;
    seen.camera.elevation_deg = 25.0;
    seen.camera.distance_m = 3000.0;  // for few tiles
    seen.viewport = {160, 120};
    return wanted;
}

// Whether the picture's detail is what fill makes of its own map for this view, raised
// over its own ground: the same tiles, bit for bit, in the same slots.
bool has_own_detail(const lm::Picture& picture, const lm::WantedDetail& wanted) {
    const lm::MapData& map = picture.map;
    lm::DetailCamera camera = wanted.seen;
    camera.camera = lm::lifted(camera.camera, lm::detail_of(map), wanted.near_level,
                               camera.exaggeration);
    lm::TileCache cache;
    std::vector<lm::DetailFrame::Made> made =
        cache.fill(lm::detail_of(map),
                   lm::detail_view(camera.camera, camera.viewport, camera.exaggeration,
                                   lm::map_extent(map.elevation), lm::height_range(map.elevation),
                                   map.water->fill.sea_level_m));
    REQUIRE(!made.empty());
    const std::size_t count = made.size();
    const lm::TileTexels expected = lm::tile_texels(std::move(made));
    return picture.detail && picture.detail->cache.size() == count &&
           picture.detail->tiles == count && picture.detail->texels.rows == expected.rows &&
           picture.detail->texels.a == expected.a && picture.detail->texels.b == expected.b &&
           picture.detail->texels.c == expected.c;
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
    lm::run(expected, commands, settings.boundary, settings.processes, settings.dt_s, 1);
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
        first.elevation, config.boundary, 0.0, first.world.forcing.rain_m_per_yr, timings);
    const lm::GroundWater& water = *first.water;
    REQUIRE(water.boundary == expected.boundary);
    REQUIRE(water.rain_m_per_yr == expected.rain_m_per_yr);
    REQUIRE(lm::hash_field(water.fill.filled) == lm::hash_field(expected.fill.filled));
    REQUIRE(lm::hash_field(water.fill.lake_depth) == lm::hash_field(expected.fill.lake_depth));
    REQUIRE(lm::hash_field(water.routing.receiver) == lm::hash_field(expected.routing.receiver));
    REQUIRE(water.routing.stack == expected.routing.stack);
    REQUIRE(water.routing.stack_cuts == expected.routing.stack_cuts);
    REQUIRE(lm::hash_field(water.drainage.area_m2) ==
            lm::hash_field(expected.drainage.area_m2));
    // The rest of the routing is not kept.
    REQUIRE(water.routing.surface.empty());
    REQUIRE(water.routing.donors.capacity() == 0);
    REQUIRE(water.routing.donor_start.capacity() == 0);
}

TEST_CASE("sim thread: a picture and a new map bring their own map's texels", "[session]") {
    const lm::Config config = check_config();
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    Seen seen;
    sim.step(lm::run_settings(config));
    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    // The uplift map is the adopted world's, which the caller has.
    REQUIRE(seen.picture->texels.same_uplift);
    REQUIRE(same_texels(seen.picture->texels, lm::texels_of(seen.picture->map, true)));

    lm::Config other = config;
    other.terrain.seed += 1;
    sim.generate(other);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    REQUIRE_FALSE(seen.new_map->texels.uplift.empty());
    REQUIRE(same_texels(seen.new_map->texels, lm::texels_of(seen.new_map->map, false)));
    REQUIRE_FALSE(seen.new_map->texels.elevation == seen.picture->texels.elevation);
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

TEST_CASE("sim thread: a picture brings the detail of its own map if it is wanted",
          "[session]") {
    const lm::Config config = check_config();
    const lm::RunSettings settings = lm::run_settings(config);
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    Seen seen;
    sim.step(settings);
    wait_idle(sim, seen);
    REQUIRE_FALSE(seen.picture->detail);
    REQUIRE(seen.picture->detail_s == 0.0);
    REQUIRE(seen.picture->since_last_s == 0.0);

    const double middle_m = 0.5 * config.map.nx * config.map.dx_m();
    const lm::WantedDetail camera = camera_over(middle_m, middle_m);
    sim.want_detail(camera);
    sim.play(settings);
    // Looked at once the run has ended, so that they are taken as soon as they come.
    std::vector<lm::Picture> pictures;
    poll_until(sim, seen, [&] {
        if (seen.picture && seen.picture->detail) {
            REQUIRE(seen.status.playing);
            pictures.push_back(std::move(*seen.picture));
        }
        seen.picture.reset();
        return pictures.size() == 3;
    });
    sim.pause();
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    for (std::size_t k = 0; k < pictures.size(); ++k) {
        REQUIRE(has_own_detail(pictures[k], camera));
        REQUIRE(pictures[k].detail_s > 0.0);
        if (k > 0) {  // RARER
            REQUIRE(pictures[k].since_last_s >= pictures[k - 1].detail_s);
        }
    }

    // A single step's picture has it too, here from an eye that the ground holds up, and
    // the world is the one without it.
    lm::WantedDetail sunk = camera;
    sunk.seen.camera.target.z = -5000.0;
    sim.want_detail(sunk);
    sim.step(settings);
    wait_idle(sim, seen);
    REQUIRE(has_own_detail(*seen.picture, sunk));
    REQUIRE(seen.picture->steps == seen.status.steps);
    check_same(seen.picture->map.world, run_alone(config, seen.status.steps));

    sim.want_detail(std::nullopt);
    sim.step(settings);
    wait_idle(sim, seen);
    REQUIRE(seen.errors.empty());
    REQUIRE_FALSE(seen.picture->detail);
}

TEST_CASE("sim thread: a picture whose detail fails is shown without it", "[session]") {
    const lm::Config config = check_config();
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    lm::WantedDetail wanted = camera_over(0.0, 0.0);
    wanted.near_level = -99;  // there is no such level
    sim.want_detail(wanted);
    sim.play(lm::run_settings(config));
    Seen seen;
    wait_idle(sim, seen);
    REQUIRE(seen.errors.size() == 1);
    REQUIRE(seen.errors[0].starts_with("Making ground between cells failed"));
    REQUIRE(seen.picture);
    REQUIRE_FALSE(seen.picture->detail);
    REQUIRE(seen.picture->steps == seen.status.steps);
    check_same(seen.picture->map.world, run_alone(config, seen.status.steps));
}

// After a picture with detail the next one is held back, and then waits for no step.
TEST_CASE("sim thread: a run that waits for its next step still shows the last one",
          "[session]") {
    const lm::Config config = check_config();
    SimThread sim;
    const double middle_m = 0.5 * config.map.nx * config.map.dx_m();
    sim.want_detail(camera_over(middle_m, middle_m));
    sim.adopt(lm::generate_world(config));
    sim.play(lm::run_settings(config));
    Seen seen;
    poll_until(sim, seen, [&] { return seen.picture && seen.status.steps > seen.picture->steps; });
    sim.set_max_steps_per_second(1e-300);
    std::int64_t steps = 0;
    poll_until(sim, seen, [&] {
        // Twice the same: a step that was under way has been counted.
        return std::exchange(steps, seen.status.steps) == steps &&
               seen.picture->steps == seen.status.steps;
    });
    REQUIRE(seen.status.playing);
    REQUIRE(seen.errors.empty());
}

TEST_CASE("sim thread: a camera wanted for one map does for another", "[session]") {
    const lm::Config config = check_config();
    lm::Config other = config;
    other.map.nx = 40;
    other.map.ny = 30;
    other.map.width_m = 0.3 * config.map.width_m;
    // In view of both maps, but with its target beyond the other one.
    lm::WantedDetail camera =
        camera_over(other.map.nx * other.map.dx_m() + 50.0, 0.5 * other.map.ny * other.map.dx_m());
    camera.seen.camera.azimuth_deg = 270.0;
    SimThread sim;
    sim.adopt(lm::generate_world(config));
    sim.want_detail(camera);
    Seen seen;
    sim.step(lm::run_settings(config));
    wait_idle(sim, seen);
    REQUIRE(has_own_detail(*seen.picture, camera));

    sim.adopt(lm::generate_world(other));
    sim.step(lm::run_settings(other));
    poll_until(sim, seen, [&] { return seen.status.idle && seen.status.steps == 1; });
    REQUIRE(seen.errors.empty());
    REQUIRE(seen.picture->map.elevation.nx() == 40);
    REQUIRE(has_own_detail(*seen.picture, camera));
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

TEST_CASE("sim thread: memory is kept while playing and given back by a pause", "[session]") {
#ifdef LM_HUGE_PAGES
    lm::Config config = check_config();
    config.map.nx = 1536;  // a map large enough for it
    config.map.ny = 1024;
    SimThread sim;
    sim.set_max_steps_per_second(1e-300);  // one step, and then it waits for the next
    sim.adopt(lm::generate_world(config));
    sim.play(lm::run_settings(config));
    Seen seen;
    poll_until(sim, seen, [&] { return seen.status.steps == 1; });
    CHECK(lm::KeepBlocks::kept_bytes() > 0);
    CHECK(lm::KeepBlocks::kept_bytes() <= 64u * 1536 * 1024);
    sim.pause();
    poll_until(sim, seen, [&] {
        return seen.status.idle && lm::KeepBlocks::kept_bytes() == 0;
    });
    sim.step(lm::run_settings(config));
    poll_until(sim, seen, [&] {
        return seen.status.idle && seen.status.steps == 2 && lm::KeepBlocks::kept_bytes() == 0;
    });
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("sim thread: memory is not kept for a run that another map replaces", "[session]") {
#ifdef LM_HUGE_PAGES
    lm::Config small = check_config();
    small.map.nx = 1536;
    small.map.ny = 1024;
    lm::Config large = check_config();
    large.map.nx = 2048;
    large.map.ny = 2048;
    World next = lm::generate_world(small);
    SimThread sim;
    sim.adopt(lm::generate_world(large));
    sim.play(lm::run_settings(large));
    Seen seen;
    poll_until(sim, seen, [&] { return seen.status.steps >= 1; });

    // Another run at once, while the worker is busy: what is kept goes by its own size.
    sim.adopt(std::move(next));
    sim.play(lm::run_settings(small));
    std::size_t most = 0;
    poll_until(sim, seen, [&] {
        const bool stepped = seen.status.steps >= 1;
        most = std::max(most, stepped ? lm::KeepBlocks::kept_bytes() : 0);
        return seen.status.steps >= 4;
    });
    CHECK(most > 0);
    CHECK(most <= 64u * 1536 * 1024);

    // A new map, which ends the run: given back before the map is made, not after. Another try
    // if this thread slept through all of the making.
    bool given_back = false;
    for (int tries = 0; tries < 5 && !given_back; ++tries) {
        sim.play(lm::run_settings(small));
        poll_until(sim, seen, [&] { return lm::KeepBlocks::kept_bytes() > 0; });
        sim.generate(large);
        poll_until(sim, seen, [&, none = false]() mutable {
            given_back = given_back || (none && seen.status.busy);
            none = lm::KeepBlocks::kept_bytes() == 0;  // before the next status
            return !seen.status.busy;
        });
    }
    CHECK(given_back);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

#ifdef __linux__
TEST_CASE("sim thread: the worker gives way to the window's thread", "[session]") {
    const auto giving_way = [] {
        int threads = 0;
        for (const fs::directory_entry& task : fs::directory_iterator("/proc/self/task")) {
            const auto id = static_cast<id_t>(std::stoul(task.path().filename().string()));
            threads += getpriority(PRIO_PROCESS, id) == lm::giving_way_nice ? 1 : 0;
        }
        return threads;
    };
    if (getpriority(PRIO_PROCESS, 0) >= lm::giving_way_nice) {
        SKIP("started with a low priority already");
    }
    REQUIRE(giving_way() == 0);
    SimThread sim;
    sim.adopt(lm::generate_world(check_config()));
    sim.step(lm::run_settings(check_config()));
    Seen seen;
    wait_idle(sim, seen);
    CHECK(giving_way() == 1);  // the pool's threads only where the program asks for it
}
#endif

TEST_CASE("sim thread: play again while playing changes the step from the next one",
          "[session]") {
    lm::Config short_steps = check_config();
    short_steps.time.dt_yr = 1000.0;
    lm::Config long_steps = short_steps;
    long_steps.time.dt_yr = 2000.0;
    const Seen seen = changed_after_first_step(
        short_steps, [&](SimThread& sim) { sim.play(lm::run_settings(long_steps)); });
    check_same(seen.picture->map.world,
               run_alone_changed(short_steps, long_steps, seen.status.steps));
}

// Values as the app's panels change them.
TEST_CASE("sim thread: a process changed while playing counts from the next step",
          "[session]") {
    const lm::Config config = check_config();
    lm::Config changed = config;
    changed.erosion.k *= 2.0;
    changed.hillslope.diffusivity_m2_per_yr *= 2.0;
    const Seen seen = changed_after_first_step(
        config, [&](SimThread& sim) { sim.play(lm::run_settings(changed)); });
    check_same(seen.picture->map.world, run_alone_changed(config, changed, seen.status.steps));
    REQUIRE_THAT(seen.picture->map.config_text,
                 ContainsSubstring("\nk = " + lm::toml_float(changed.erosion.k) + "\n"));
}

TEST_CASE("sim thread: uplift and rain changed while playing count from the next step",
          "[session]") {
    const lm::Config config = check_config();
    const double uplift = 2.0 * config.uplift.rate_m_per_yr;
    REQUIRE(uplift > 0.0);
    const Seen seen = changed_after_first_step(config, [&](SimThread& sim) {
        sim.set_forcing_now(CommandKind::set_uplift_rate, uplift);
        sim.set_forcing_now(CommandKind::set_rain, 2.5);
    });
    REQUIRE(seen.status.pending_changes == 0);

    const double after_first_s = config.time.dt_yr * lm::seconds_per_year;
    lm::CommandQueue commands;
    commands.push({after_first_s, CommandKind::set_uplift_rate, uplift});
    commands.push({after_first_s, CommandKind::set_rain, 2.5});
    check_same(seen.picture->map.world, run_alone(config, seen.status.steps, commands));
}

TEST_CASE("sim thread: a change does not start a run again that an error has just stopped",
          "[session]") {
    const lm::Config config = check_config();
    lm::Config overflowing = config;
    overflowing.erosion.k = 1e305;
    // Only poll tells that the step has failed, and here it must not be called before the
    // change. A worker that was too slow for the wait gets a longer one.
    for (const int wait_ms : {50, 500, 5000}) {
        SimThread sim;
        sim.adopt(lm::generate_world(config));
        sim.play(lm::run_settings(overflowing));
        std::this_thread::sleep_for(std::chrono::milliseconds(wait_ms));
        sim.play(lm::run_settings(config));
        Seen seen;
        seen.take(sim);
        if (seen.errors.empty()) {
            continue;
        }
        REQUIRE_THAT(seen.errors[0], ContainsSubstring("Step failed"));
        REQUIRE_FALSE(seen.status.playing);
        REQUIRE(seen.status.steps == 0);
        // Now that it is known, the run can be started.
        sim.play(lm::run_settings(config));
        poll_until(sim, seen, [&] { return seen.status.steps >= 1; });
        REQUIRE(seen.errors.size() == 1);
        return;
    }
    FAIL("the refused step was not reported within 5 s");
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
    REQUIRE_THAT(seen.new_map->message, ContainsSubstring("opened"));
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
    REQUIRE_THAT(seen.errors[1], ContainsSubstring("Opening the saved world failed"));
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
