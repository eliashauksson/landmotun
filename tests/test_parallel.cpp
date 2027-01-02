// The pool (core/parallel.hpp), and the two things that keep results bit for
// bit with it: the floods (sim/floods.hpp) and the same results for any
// number of threads.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifdef __linux__
#include <sys/resource.h>
#include <unistd.h>
#endif

#include <catch2/catch_test_macros.hpp>

#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "core/sea_level.hpp"
#include "core/units.hpp"
#include "io/config.hpp"
#include "same_world.hpp"
#include "sim/channels.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/floods.hpp"
#include "sim/flow.hpp"
#include "sim/neighbours.hpp"
#include "sim/river_stack.hpp"
#include "sim/terrain.hpp"
#include "sim/uplift.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

namespace {

using Cell = std::pair<double, std::uint32_t>;  // level, index
using Reference = std::priority_queue<Cell, std::vector<Cell>, std::greater<>>;

// Sets the number of threads for one scope.
struct Threads {
    explicit Threads(unsigned count) { lm::set_thread_count(count); }
    ~Threads() { lm::set_thread_count(0); }
    Threads(const Threads&) = delete;
    Threads& operator=(const Threads&) = delete;
};

lm::Config check_config() { return lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml"); }

// Generated ground cut into levels `step` metres apart, so that it is full of
// lakes, flats and equal heights.
lm::Field2D<double> terraced(int cells, double step) {
    lm::Config config = check_config();
    config.map.nx = cells;
    config.map.ny = cells;
    lm::Field2D<double> z = lm::generate_bedrock(config);
    for (double& v : z.values()) {
        v = step * std::floor(v / step);
    }
    return z;
}

// One of the two surfaces the plain way: every cell goes through one queue of
// (level, index), and value(height, L) is what it gets when reached from L.
template <typename Value>
lm::Field2D<double> reference_flood(const lm::Field2D<double>& z, const lm::DepressionFill& fill,
                                    Value value) {
    lm::Field2D<double> surface = z;
    std::vector<std::uint8_t> done(z.size(), 0);
    Reference queue;
    for (std::uint32_t k = 0; k < z.size(); ++k) {
        if (fill.base_level.values()[k] != 0) {
            done[k] = 1;
            surface.values()[k] = fill.sea.values()[k] != 0 ? lm::sea_level_m : z.values()[k];
            queue.push({surface.values()[k], k});
        }
    }
    while (!queue.empty()) {
        const auto [level, k] = queue.top();
        queue.pop();
        lm::detail::for_neighbours(k, z.nx(), z.ny(), [&](std::uint32_t n) {
            if (done[n] == 0) {
                done[n] = 1;
                surface.values()[n] = value(z.values()[n], level);
                queue.push({surface.values()[n], n});
            }
        });
    }
    return surface;
}

// The first cell in which the surfaces that the floods find differ from the
// references, or "same".
std::string flood_difference(const lm::Field2D<double>& z, const lm::BoundaryConfig& boundary) {
    const lm::DepressionFill fill = lm::fill_depressions(z, boundary);
    const auto compare = [&](const char* name, const lm::Field2D<double>& found,
                             const lm::Field2D<double>& expected) -> std::string {
        for (std::size_t k = 0; k < z.size(); ++k) {
            if (found.values()[k] != expected.values()[k]) {
                return std::string(name) + " at cell " + std::to_string(k);
            }
        }
        return "same";
    };
    const lm::Field2D<double> filled = reference_flood(
        z, fill, [](double height, double level) { return std::max(height, level); });
    const lm::Field2D<double> routed =
        reference_flood(z, fill, [](double height, double level) {
            return height > level ? height : level + lm::routing_epsilon_m;
        });
    std::string result = compare("filled", fill.filled, filled);
    if (result == "same") {
        result = compare("routing surface", lm::route_flow(z, fill).surface, routed);
    }
    // Nor does either surface depend on the tiles, or on how near `near` is at first.
    lm::Field2D<double> found = z;
    for (const int side : {1, 2, 7, 64}) {
        if (result == "same") {
            found.fill(-7.0);
            lm::detail::fill_in_tiles(z.nx(), z.ny(), z.values(), fill.sea.values(),
                                      fill.base_level.values(), lm::sea_level_m, found.values(),
                                      side);
            result = compare(("filled in tiles of " + std::to_string(side)).c_str(), found, filled);
        }
    }
    for (const double near_m : {0.0, 2.5e-6, 1e3}) {
        if (result == "same") {
            found.fill(-7.0);
            lm::detail::route_in_pools(z.nx(), z.ny(), z.values(), fill.base_level.values(),
                                       filled.values(), found.values(), near_m);
            result = compare(("routed with near at " + std::to_string(near_m)).c_str(), found,
                             routed);
        }
    }
    return result;
}

// Heights drawn cell by cell from lowest + step * (0 .. levels - 1).
lm::Field2D<double> random_ground(int nx, int ny, std::uint64_t seed, double lowest, double step,
                                  std::uint64_t levels) {
    lm::Field2D<double> z(nx, ny, 100.0);
    lm::Xoshiro256ss rng(seed);
    for (double& v : z.values()) {
        v = lowest + step * static_cast<double>(rng.next() % levels);
    }
    return z;
}

template <typename T>
bool same(const lm::Field2D<T>& a, const lm::Field2D<T>& b) {
    return a.nx() == b.nx() && a.ny() == b.ny() &&
           std::equal(a.values().begin(), a.values().end(), b.values().begin());
}

bool same(const lm::DepressionFill& a, const lm::DepressionFill& b) {
    return same(a.filled, b.filled) && same(a.lake_depth, b.lake_depth) && same(a.sea, b.sea) &&
           same(a.base_level, b.base_level);
}

bool same(const lm::FlowRouting& a, const lm::FlowRouting& b) {
    return same(a.surface, b.surface) && same(a.receiver, b.receiver) &&
           a.donor_start == b.donor_start && a.donors == b.donors && a.stack == b.stack &&
           a.stack_cuts == b.stack_cuts && a.max_lift_m == b.max_lift_m;
}

bool same(const lm::Drainage& a, const lm::Drainage& b) {
    return same(a.upstream_cells, b.upstream_cells) && same(a.area_m2, b.area_m2) &&
           same(a.discharge_m3_s, b.discharge_m3_s) &&
           a.water.inputs.value() == b.water.inputs.value() &&
           a.water.outputs.value() == b.water.outputs.value() && a.to_sea_m3_s == b.to_sea_m3_s &&
           a.off_edges_m3_s == b.off_edges_m3_s;
}

// What a run counts and sums, in which a count or a maximum put together wrongly
// shows though the world is the same.
void check_same_report(const lm::RunResult& a, const lm::RunResult& b) {
    CHECK(a.rock.inputs.value() == b.rock.inputs.value());
    CHECK(a.rock.outputs.value() == b.rock.outputs.value());
    CHECK(a.rock_limit_m3 == b.rock_limit_m3);
    using Sum = lm::CompensatedSum lm::RunResult::*;
    using R = lm::RunResult;
    for (const Sum sum :
         {&R::uplift_m3, &R::sinking_m3, &R::delivered_m3, &R::eroded_m3, &R::deposited_m3,
          &R::lake_river_m3, &R::lake_creep_m3, &R::diffusion_in_m3, &R::diffusion_out_m3, &R::delta_m3,
          &R::delta_export_m3, &R::delta_bypass_m3, &R::marsh_m3, &R::slide_cut_m3,
          &R::slide_deposited_m3, &R::slide_lake_m3, &R::slide_out_m3, &R::handed_creep_m3,
          &R::handed_debris_m3, &R::handed_lake_m3, &R::handed_out_m3}) {
        CHECK((a.*sum).value() == (b.*sum).value());
    }
    CHECK(a.bisected_cells == b.bisected_cells);
    CHECK(a.unconverged_cells == b.unconverged_cells);
    CHECK(a.iterations == b.iterations);
    CHECK(a.shut_in_fans == b.shut_in_fans);
    CHECK(a.eroded_cells == b.eroded_cells);
    CHECK(a.deposited_cells == b.deposited_cells);
    CHECK(a.clamped_cells == b.clamped_cells);
    CHECK(a.river_cells == b.river_cells);
    CHECK(a.hillside_cells == b.hillside_cells);
    CHECK(a.floor_cells == b.floor_cells);
    CHECK(a.slid_cells == b.slid_cells);
    CHECK(a.slide_sweeps == b.slide_sweeps);
    CHECK(a.full_lakes == b.full_lakes);
    CHECK(a.passes == b.passes);
    CHECK(a.most_passes == b.most_passes);
    CHECK(a.lowest_flux_m == b.lowest_flux_m);
    CHECK(a.most_slide_sweeps == b.most_slide_sweeps);
    CHECK(a.slide_left_over_m == b.slide_left_over_m);
}

}  // namespace

TEST_CASE("parallel: every range runs once, whatever the threads", "[parallel]") {
    for (const unsigned threads : {1u, 2u, 8u}) {
        const Threads set(threads);
        std::vector<int> runs(1000, 0);
        std::atomic<bool> as_cut{true};
        lm::parallel_for(runs.size(), 7, [&](std::size_t begin, std::size_t end) {
            as_cut = as_cut && begin % 7 == 0 && end == std::min<std::size_t>(begin + 7, 1000);
            for (std::size_t k = begin; k < end; ++k) {
                ++runs[k];
            }
        });
        CHECK(as_cut);
        CHECK(runs == std::vector<int>(1000, 1));
    }
    lm::parallel_for(0, 1, [](std::size_t, std::size_t) { FAIL("nothing to do"); });
    CHECK_THROWS_AS(lm::parallel_for(1, 0, [](std::size_t, std::size_t) {}),
                    std::invalid_argument);
}

TEST_CASE("parallel: the lowest range's exception comes out", "[parallel]") {
    for (const unsigned threads : {1u, 8u}) {
        const Threads set(threads);
        std::atomic<int> runs{0};
        std::string message;
        try {
            lm::parallel_for(100, 1, [&](std::size_t begin, std::size_t) {
                ++runs;
                if (begin == 30 || begin == 60) {
                    throw std::runtime_error(std::to_string(begin));
                }
            });
        } catch (const std::runtime_error& error) {
            message = error.what();
        }
        CHECK(message == "30");
        CHECK(runs == 100);
        CHECK_THROWS_AS(
            lm::parallel_invoke([] {}, [] { throw std::logic_error("second"); }),
            std::logic_error);
    }
}

TEST_CASE("parallel: calls may nest and come from several threads", "[parallel]") {
    const Threads set(4);
    std::atomic<int> total{0};
    const auto nested = [&total] {
        lm::parallel_for(16, 1, [&total](std::size_t, std::size_t) {
            lm::parallel_for(16, 1, [&total](std::size_t, std::size_t) { ++total; });
        });
    };
    std::thread other(nested);
    nested();
    other.join();
    CHECK(total == 2 * 16 * 16);
}

#ifdef __linux__
TEST_CASE("parallel: the pool gives way if asked to, and its callers don't", "[parallel]") {
    const auto own_nice = [] {
        return getpriority(PRIO_PROCESS, static_cast<id_t>(gettid()));
    };
    const int usual = own_nice();
    if (usual >= lm::giving_way_nice) {
        SKIP("started with a low priority already");
    }
    const std::thread::id caller = std::this_thread::get_id();
    const Threads set(4);
    for (const bool gives_way : {true, false}) {
        CAPTURE(gives_way);
        lm::set_pool_gives_way(gives_way);
        std::atomic<int> started = 0;
        std::atomic<int> others = 0;
        std::atomic<int> wrong = 0;
        lm::parallel_for(4, 1, [&](std::size_t, std::size_t) {
            const bool is_caller = std::this_thread::get_id() == caller;
            others += is_caller ? 0 : 1;
            wrong += own_nice() == (is_caller || !gives_way ? usual : lm::giving_way_nice) ? 0 : 1;
            // Each range waits for the others, so that four threads take one each.
            for (++started; started < 4;) {
                std::this_thread::yield();
            }
        });
        CHECK(others == 3);
        CHECK(wrong == 0);
    }
    std::thread other([&] {
        lm::give_way();
        CHECK(own_nice() == lm::giving_way_nice);
    });
    other.join();
    CHECK(own_nice() == usual);
}
#endif

TEST_CASE("flood queue: the order of a queue of (level, index)", "[flow]") {
    constexpr double tiny = std::numeric_limits<double>::denorm_min();
    const std::vector<double> starts{-1e300, -1000.0, -1.5, -tiny, -0.0, 0.0,
                                     tiny,   1.0,     1000.0, 1e300};
    lm::Xoshiro256ss rng(7);
    for (int round = 0; round < 200; ++round) {
        lm::detail::FloodQueue queue;
        Reference reference;
        std::uint32_t next = 0;
        const auto push = [&](double level) {
            // Indices in no order, and different.
            const std::uint32_t index = (next++ * 2654435761u) % 1000003u;
            queue.push(level, index);
            reference.push({level, index});
        };
        for (const double level : starts) {
            if (rng.next() % 2 == 0) {
                push(level);
                push(level);
            }
        }
        push(-0.0);
        push(0.0);
        for (int pops = 0; !reference.empty(); ++pops) {
            REQUIRE_FALSE(queue.empty());
            const lm::detail::Queued cell = queue.pop();
            const auto [level, index] = reference.top();
            reference.pop();
            REQUIRE(cell.level == level);
            REQUIRE(cell.index == index);
            // As a flood does: only levels above the one just taken, many of
            // them equal to one another.
            if (pops < 300) {
                const double up = std::nextafter(level, std::numeric_limits<double>::infinity());
                const double near = level + static_cast<double>(1 + rng.next() % 3) * 0.5;
                for (const double higher : {up, near, level + 1e200}) {
                    if (higher > level && rng.next() % 2 == 0) {
                        push(higher);
                    }
                }
            }
        }
        REQUIRE(queue.empty());
    }
}

TEST_CASE("flood queue: a level not above the last taken is refused", "[flow]") {
    lm::detail::FloodQueue queue;
    queue.push(2.0, 1);
    queue.pop();
    CHECK_THROWS_AS(queue.push(2.0, 0), std::logic_error);
    CHECK_THROWS_AS(queue.push(1.0, 5), std::logic_error);
}

TEST_CASE("floods: both surfaces as a plain queue gives them", "[flow]") {
    const auto check = [](std::string_view ground, const lm::Field2D<double>& z,
                          const lm::BoundaryConfig& boundary) {
        INFO(ground);
        CHECK(flood_difference(z, boundary) == "same");
    };
    const lm::Config small = check_config();
    for (const double step : {0.5, 20.0, 100.0}) {
        check("terraces", terraced(200, step), small.boundary);
    }
    check("check-64", lm::generate_bedrock(small), small.boundary);

    lm::Config config = lm::load_config(LM_SOURCE_DIR "/configs/default.toml");
    config.map = {.width_m = 25600.0, .nx = 256, .ny = 256};
    const lm::Field2D<double> new_map = lm::generate_bedrock(config);
    check("new map", new_map, config.boundary);
    check("new map, west outlet", new_map, west_outlet);
    // Smaller, for the time it takes: after steps that fill lakes and build deltas.
    config.map = {.width_m = 12800.0, .nx = 128, .ny = 128};
    lm::World world = lm::generate_world(config);
    lm::CommandQueue commands;
    const lm::RunResult run =
        lm::run(world, commands, config.boundary, config.processes(),
                config.time.dt_yr * lm::seconds_per_year, 50);
    CHECK(run.full_lakes > 0);
    check("stepped map", world.elevation(), config.boundary);
    check("stepped map, west outlet", world.elevation(), west_outlet);

    // Nearly every cell a pit or a peak, with sea; then steps of half an epsilon.
    for (const std::uint64_t seed : {1u, 2u, 3u}) {
        check("random", random_ground(200, 150, seed, -50.0, 0.01, 20000), all_outlet);
        check("random, west outlet", random_ground(200, 150, seed, -50.0, 0.01, 20000),
              west_outlet);
        check("random within epsilons",
              random_ground(200, 150, seed, 10.0, 0.5 * lm::routing_epsilon_m, 8), west_outlet);
    }
    check("row", random_ground(500, 1, 4, 1.0, 0.1, 300), all_outlet);
    check("row, west outlet", random_ground(500, 1, 5, 1.0, 0.1, 300), west_outlet);
    check("column", random_ground(1, 500, 6, 1.0, 0.1, 300), all_outlet);

    // A plateau behind a wall with one gap, and the same with a pit in it.
    lm::Field2D<double> plateau(60, 40, 100.0);
    plateau.fill(10.0);
    for (int j = 0; j < 40; ++j) {
        plateau(0, j) = j == 13 ? 5.0 : 20.0;
    }
    check("plateau", plateau, west_outlet);
    for (int j = 20; j < 30; ++j) {
        for (int i = 30; i < 45; ++i) {
            plateau(i, j) = 10.0 - 0.5 * (j - 19);
        }
    }
    check("plateau with a pit", plateau, west_outlet);

    // Ground below the sea that no outlet reaches: a lake below 0 m.
    lm::Field2D<double> basin = random_ground(60, 40, 7, -80.0, 0.1, 500);
    for (int j = 0; j < 40; ++j) {
        basin(0, j) = 3.0;
    }
    check("basin below the sea", basin, west_outlet);
}

TEST_CASE("parallel: threads do not change results", "[parallel]") {
    const lm::Config config = check_config();
    const double dt_s = config.time.dt_yr * lm::seconds_per_year;
    struct Results {
        lm::Field2D<double> bedrock;
        lm::Field2D<double> smoothed;  // THE BROAD PATTERN's s
        lm::Field2D<double> smoothed_in_blocks;  // of 2 cells, on another map
        lm::FilledAndRouted together;
        lm::Drainage drainage;
        // The world after a run and its report: every cell a river's, then rivers
        // and hillsides apart; both without deposition, then with it; then the last
        // again, which carries THE LOAD, with fans in the lakes; then with gravel on the
        // river beds too. The last, with valley floors too, is of another world, on ground
        // that sinks, with a share that the sea lets go, so that marshes grow.
        std::vector<std::pair<lm::World, lm::RunResult>> runs;
    };
    const auto results = [&](unsigned threads) {
        const Threads set(threads);
        lm::Config large = config;
        large.map.nx = 300;
        large.map.ny = 217;
        large.geology.hard_fraction = 0.5;  // check-64's rock is uniform
        Results made{lm::generate_bedrock(large), {}, {}, {}, {}, {}};
        made.smoothed = lm::smoothed_ground(made.bedrock, 3000.0);
        lm::Config even = large;
        even.map.ny = 210;
        made.smoothed_in_blocks = lm::smoothed_ground(lm::generate_bedrock(even), 1e6);
        std::vector<lm::Timing> timings;
        made.together = lm::fill_and_route(made.bedrock, large.boundary, 0.0, timings);
        made.drainage = lm::accumulate_drainage(made.together.routing, made.together.fill, 1.3);
        large.landslides = {0.05, 0.1, 0.3};  // check-64's are off
        lm::World start = lm::generate_world(large);
        const auto run = [&] {
            lm::CommandQueue commands;
            auto& [world, report] = made.runs.emplace_back(start, lm::RunResult{});
            report = lm::run(world, commands, large.boundary, large.processes(), dt_s, 3);
        };
        for (const double g : {0.0, 0.5}) {
            for (const double channel_area_m2 : {0.0, 50000.0}) {
                large.erosion.g = g;
                large.erosion.g_sediment = g;
                large.erosion.channel_area_m2 = channel_area_m2;
                run();
            }
        }
        large.delta.lake_topset_slope = 0.001;
        run();
        large.erosion.gravel_scale_m = 1.0;
        run();
        large.floors = {1e-6, 3e-7, 5000.0};
        large.uplift.sinking_share = 0.5;
        large.delta.kept_share = 0.5;
        start = lm::generate_world(large);
        run();
        return made;
    };
    const Results one = results(1);
    // Made together, as a step makes them, and one by one.
    const lm::DepressionFill fill = lm::fill_depressions(one.bedrock, config.boundary);
    CHECK(same(one.together.fill, fill));
    CHECK(same(one.together.routing, lm::route_flow(one.bedrock, fill)));
    REQUIRE(one.together.routing.pieces() >= 2);
    for (const std::size_t with_channels : {1u, 3u, 4u, 5u, 6u}) {
        CHECK(one.runs[with_channels].second.river_cells > 0);
        CHECK(one.runs[with_channels].second.hillside_cells > 0);
    }
    CHECK(one.runs[3].second.most_passes > 1);
    CHECK(lm::world_difference(one.runs[4].first, one.runs[3].first).has_value());
    CHECK(lm::world_difference(one.runs[5].first, one.runs[4].first).has_value());
    CHECK(one.runs[6].second.floor_cells > 0);
    CHECK(one.runs[6].second.marsh_m3.value() > 0.0);
    for (const unsigned threads : {2u, 3u, 8u}) {
        const Results many = results(threads);
        CHECK(same(many.bedrock, one.bedrock));
        CHECK(same(many.smoothed, one.smoothed));
        CHECK(same(many.smoothed_in_blocks, one.smoothed_in_blocks));
        CHECK(same(many.together.fill, one.together.fill));
        CHECK(same(many.together.routing, one.together.routing));
        CHECK(same(many.drainage, one.drainage));
        for (std::size_t k = 0; k < one.runs.size(); ++k) {
            check_same(many.runs[k].first, one.runs[k].first);
            check_same_report(many.runs[k].second, one.runs[k].second);
        }
    }
}

TEST_CASE("parallel: a step over pieces of the stack is the step over all of it", "[parallel]") {
    for (const bool every_tree : {true, false}) {
        CAPTURE(every_tree);
        const lm::Config config = every_tree ? terrain_config() : large_terrain_config();
        const double dt_s = 1000.0 * lm::seconds_per_year;
        const lm::World start = lm::generate_world(config);
        std::vector<lm::Timing> timings;
        lm::GroundWater pieces = lm::ground_water(start.elevation(), config.boundary, 0.0,
                                                  start.forcing.rain_m_per_yr, timings);
        if (every_tree) {
            pieces.routing = cut_at_every_root(std::move(pieces.routing));
        }
        lm::GroundWater whole = pieces;
        whole.routing.stack_cuts.clear();
        REQUIRE(pieces.routing.pieces() >= (every_tree ? 100 : 2));
        REQUIRE(whole.routing.pieces() == 1);
        const double rain = pieces.rain_m_per_yr;
        CHECK(same(lm::accumulate_drainage(pieces.routing, pieces.fill, rain),
                   lm::accumulate_drainage(whole.routing, whole.fill, rain)));

        // On the large map few variants, for the time it takes: at g = 0 what is handed
        // over has a walk of its own, above it is in the erosion's.
        using Values = std::vector<double>;
        for (const double n : every_tree ? Values{1.0, 2.0} : Values{1.0}) {
            for (const double g : {0.0, 0.5}) {
                for (const double channel_area_m2 :
                     every_tree ? Values{0.0, 200'000.0} : Values{200'000.0}) {
                    CAPTURE(n, g, channel_area_m2);
                    lm::ErosionConfig erosion = one_material(1e-5, 0.5, n, g);
                    erosion.channel_area_m2 = channel_area_m2;
                    // Slopes that fail often, so that much is handed over.
                    const lm::Processes processes{erosion, {0.5}, test_delta, {0.05, 0.1, 0.2}};
                    const auto step = [&](lm::World& world, const lm::GroundWater& water) {
                        lm::CommandQueue commands;
                        return lm::run(world, commands, config.boundary, processes, dt_s, 1,
                                       &water);
                    };
                    lm::World a = start;
                    lm::World b = start;
                    const lm::RunResult in_pieces = step(a, pieces);
                    check_same_report(in_pieces, step(b, whole));
                    check_same(a, b);
                    CHECK(in_pieces.lake_river_m3.value() > 0.0);
                    CHECK((in_pieces.handed_lake_m3.value() > 0.0) ==
                          (channel_area_m2 > 0.0 && g == 0.0));
                    CHECK((in_pieces.handed_creep_m3.value() > 0.0) == (channel_area_m2 > 0.0));
                }
            }
        }
    }
}

TEST_CASE("parallel: pools beside the same ground do not write into each other", "[flow][parallel]") {
    // Many small pools, most of them beside another's rim. A cell of the rim that set the
    // cells of both pools gave another surface only now and then, so often and with more
    // threads than cores.
    const Threads set(8);
    const lm::Field2D<double> z = random_ground(400, 300, 21, 10.0, 0.01, 20000);
    const lm::DepressionFill fill = lm::fill_depressions(z, all_outlet);
    const lm::Field2D<double> expected =
        reference_flood(z, fill, [](double height, double level) {
            return height > level ? height : level + lm::routing_epsilon_m;
        });
    lm::Field2D<double> found = z;
    int wrong = 0;
    for (int run = 0; run < 100; ++run) {
        lm::detail::route_in_pools(z.nx(), z.ny(), z.values(), fill.base_level.values(),
                                   fill.filled.values(), found.values());
        wrong += same(found, expected) ? 0 : 1;
    }
    CHECK(wrong == 0);
}

TEST_CASE("parallel: erosion adds up what it reports in the order of one walk", "[parallel]") {
    const lm::Config config = large_terrain_config();
    const lm::Field2D<double> ground = lm::generate_world(config).elevation();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(ground, config.boundary, 0.0, 1.0, timings);
    // Areas of many magnitudes, so that the fluxes are too: a term of ROUNDING is two
    // powers of two, and a sum of terms of like size is the same in any order.
    lm::Field2D<double> area = ground;
    lm::Xoshiro256ss rng(11);
    for (double& a : area.values()) {
        a = std::pow(10.0, static_cast<double>(rng.next() % 4000) * 0.01 - 34.0);
    }
    const lm::Field2D<double> sediment(ground.nx(), ground.ny(), ground.dx());
    struct Eroded {
        lm::ErosionReport report;
        lm::RawVector<double> q_in;
        lm::Field2D<double> surface;
        lm::LakeGroups lakes;
    };
    const auto erode = [&](const lm::FlowRouting& routing, double g) {
        lm::Field2D<double> surface = ground;
        lm::RawVector<double> q_in;
        lm::LakeGroups lakes = lm::find_lake_groups(ground, water.fill, routing,
                                                    lm::CellRise(0.0, {}, water.fill));
        std::ranges::fill(lakes.river, 7.0);  // what an earlier erosion left must not count
        const lm::ErosionReport report = lm::erode_and_deposit(
            surface, ground, sediment, water.fill, routing, area, water.drainage.upstream_cells,
            // The rise only loosens the tolerance of PASSES, so that some flux is negative.
            {.k_dt = 0.1, .m = 0.5, .n = 1.0, .g = g, .rise_m = 3e5, .k_dt_sediment = 0.1,
             .g_sediment = g},
            q_in, lakes);
        return Eroded{report, q_in, surface, lakes};
    };
    // FLUX of the final heights and its part of ROUNDING (sim/erosion.hpp), along the whole
    // stack; then ROUNDING's part of each cell.
    const auto receiver = water.routing.receiver.values();
    const auto one_walk = [&](const Eroded& eroded) {
        lm::LakeGroups lakes = eroded.lakes;
        std::ranges::fill(lakes.pending, 0.0);
        std::vector<double> q(receiver.size(), 0.0);
        double rounding_m = 0.0;
        std::size_t rests = 0;
        std::size_t wrong_rivers = 0;
        const auto add = [&](double& to, double what) {
            to += what;
            if (what != 0.0) {
                rounding_m += lm::half_spacing(what) + lm::half_spacing(to);
            }
        };
        for (auto it = water.routing.stack.rbegin(); it != water.routing.stack.rend(); ++it) {
            const std::uint32_t c = *it;
            const std::uint32_t r = receiver[c];
            if (lakes.is_exit(c)) {
                const std::size_t g = lakes.group_of_exit(c);
                const double pending = lakes.pending[g];
                const double taken = std::min(std::max(pending, 0.0), lakes.capacity[g]);
                wrong_rivers += eroded.lakes.river[g] == taken ? 0 : 1;
                const double rest = pending - taken;
                rests += rest != 0.0 ? 1 : 0;
                add(q[c], rest);
            }
            if (r != c) {
                add(lakes.is_lake(c) && !lakes.is_lake(r)
                        ? lakes.pending[static_cast<std::size_t>(lakes.slot[c])]
                        : q[r],
                    q[c] + (ground.values()[c] - eroded.surface.values()[c]));
            }
        }
        CHECK(rests > 0);
        CHECK(wrong_rivers == 0);
        // The cells' own part is added up in blocks, each and all of them compensated, so
        // it is that of any order but for the last digits.
        lm::CompensatedSum of_cells_m;
        for (std::size_t c = 0; c < q.size(); ++c) {
            const double e = ground.values()[c] - eroded.surface.values()[c];
            of_cells_m.add(e != 0.0 ? lm::half_spacing(e) : 0.0);
        }
        return std::pair(q, (rounding_m + of_cells_m.value()) * (ground.dx() * ground.dx()));
    };
    const lm::FlowRouting every_tree = cut_at_every_root(water.routing);
    lm::FlowRouting whole = water.routing;
    whole.stack_cuts.clear();
    for (const double g : {0.0, 4.0}) {
        CAPTURE(g);
        const Eroded first = erode(whole, g);
        const lm::ErosionReport& expected = first.report;
        const auto [walked_q, walked_rounding_m3] = one_walk(first);
        CHECK(std::ranges::equal(first.q_in, walked_q));
        CHECK(std::abs(expected.rounding_m3 - walked_rounding_m3) <=
              4.0 * lm::half_spacing(walked_rounding_m3));
        if (g > 0.0) {
            CHECK(expected.lowest_flux_m < 0.0);
        }
        for (const lm::FlowRouting* routing : {&water.routing, &every_tree}) {
            const Eroded again = erode(*routing, g);
            const lm::ErosionReport& report = again.report;
            CHECK(again.q_in == first.q_in);
            CHECK(report.rounding_m3 == expected.rounding_m3);
            CHECK(report.lowest_flux_m == expected.lowest_flux_m);
            CHECK(report.delivered_m3 == expected.delivered_m3);
            CHECK(report.passes == expected.passes);
        }
    }
}

TEST_CASE("parallel: a step with gravel is the same however the river trees are cut",
          "[parallel][gravel]") {
    const lm::Config config = large_terrain_config();
    const lm::Field2D<double> ground = lm::generate_world(config).elevation();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(ground, config.boundary, 0.0, 1.0, timings);
    const lm::FlowRouting every_tree = cut_at_every_root(water.routing);
    lm::FlowRouting whole = water.routing;
    whole.stack_cuts.clear();
    // Every dry cell is a river cell. The whole stack is then one run of trees that is split
    // into tasks and a trunk, and with each tree on its own none is.
    const lm::RawVector<std::uint8_t> river(ground.size(), 1);
    const lm::detail::RiverStack split(whole, river);
    const lm::detail::RiverStack unsplit(every_tree, river);
    REQUIRE(whole.pieces() == 1);
    REQUIRE(split.parts() > 2);
    REQUIRE(unsplit.parts() == every_tree.pieces());

    std::vector<double> handed(ground.size());
    lm::Field2D<double> sediment = ground;
    lm::Xoshiro256ss rng(12);
    for (std::size_t c = 0; c < handed.size(); ++c) {
        handed[c] = water.fill.holds_level(c) ? 0.0 : 0.3 * rng.uniform01();
        sediment.values()[c] = 3.0 * rng.uniform01();
    }
    struct Eroded {
        lm::ErosionReport report;
        lm::RawVector<double> q_in;
        std::vector<double> rock_cut;
        lm::Field2D<double> surface;
        lm::LakeGroups lakes;
    };
    const auto erode = [&](const lm::FlowRouting& routing) {
        Eroded made{{}, {}, std::vector<double>(ground.size(), 0.0), ground,
                    lm::find_lake_groups(ground, water.fill, routing,
                                         lm::CellRise(0.0, {}, water.fill))};
        made.report = lm::erode_and_deposit(
            made.surface, ground, sediment, water.fill, routing, water.drainage.area_m2,
            water.drainage.upstream_cells,
            {.k_dt = 0.002, .m = 0.5, .n = 1.0, .g = 1.0, .rise_m = 1.0, .k_dt_sediment = 0.004,
             .g_sediment = 2.0, .handed = handed, .gravel_scale_m = 1.0,
             .rock_cut = made.rock_cut},
            made.q_in, made.lakes, river);
        return made;
    };
    const Eroded one = erode(every_tree);
    REQUIRE(one.report.passes > 2);
    REQUIRE(std::ranges::max(one.lakes.river) > 0.0);  // lakes take part
    REQUIRE(std::ranges::max(one.rock_cut) > 0.0);
    for (const auto* routing : std::initializer_list<const lm::FlowRouting*>{&whole, &water.routing}) {
        const Eroded other = erode(*routing);
        CHECK(other.report.passes == one.report.passes);
        CHECK(other.report.delivered_m3 == one.report.delivered_m3);
        CHECK(other.report.iterations == one.report.iterations);
        CHECK(same(other.surface, one.surface));
        CHECK((other.rock_cut == one.rock_cut));  // not printed: one value a cell
        CHECK((other.q_in == one.q_in));
        CHECK((other.lakes.river == one.lakes.river));
    }
}

TEST_CASE("a lake that no river reaches keeps nothing of an earlier erosion", "[sim][erosion]") {
    const lm::Config config = large_terrain_config();
    const lm::Field2D<double> ground = lm::generate_world(config).elevation();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(ground, config.boundary, 0.0, 1.0, timings);
    const auto rivers = lm::find_river_cells(water.fill, water.drainage.area_m2,
                                             50.0 * ground.dx() * ground.dx());
    lm::LakeGroups lakes = lm::find_lake_groups(ground, water.fill, water.routing,
                                                lm::CellRise(0.0, {}, water.fill));
    std::ranges::fill(lakes.river, -7.0);
    lm::Field2D<double> surface = ground;
    lm::RawVector<double> q_in;
    lm::erode_and_deposit(surface, ground, lm::Field2D<double>(ground.nx(), ground.ny(), ground.dx()),
                          water.fill, water.routing, water.drainage.area_m2,
                          water.drainage.upstream_cells,
                          {.k_dt = 0.1, .m = 0.5, .n = 1.0, .g = 1.0, .k_dt_sediment = 0.1,
                           .g_sediment = 1.0},
                          q_in, lakes, rivers.river);
    CHECK(std::ranges::count(lakes.river, -7.0) == 0);
    CHECK(std::ranges::count(lakes.river, 0.0) > 0);
    CHECK(std::ranges::any_of(lakes.river, [](double m) { return m > 0.0; }));
}
