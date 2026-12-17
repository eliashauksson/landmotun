// The pool (core/parallel.hpp), and the two things that keep results bit for
// bit with it: the floods' queue (sim/neighbours.hpp) and the same results for
// any number of threads.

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
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "core/sea_level.hpp"
#include "core/units.hpp"
#include "io/config.hpp"
#include "same_world.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/neighbours.hpp"
#include "sim/terrain.hpp"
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

// The surface of ROUTING SURFACE the plain way: one queue of (level, index).
lm::Field2D<double> reference_surface(const lm::Field2D<double>& z, const lm::DepressionFill& fill) {
    lm::Field2D<double> s = z;
    std::vector<std::uint8_t> done(z.size(), 0);
    Reference queue;
    for (std::uint32_t k = 0; k < z.size(); ++k) {
        if (fill.base_level.values()[k] != 0) {
            done[k] = 1;
            s.values()[k] = fill.sea.values()[k] != 0 ? lm::sea_level_m : z.values()[k];
            queue.push({s.values()[k], k});
        }
    }
    while (!queue.empty()) {
        const auto [level, k] = queue.top();
        queue.pop();
        lm::detail::for_neighbours(k, z.nx(), z.ny(), [&](std::uint32_t n) {
            if (done[n] == 0) {
                done[n] = 1;
                const double height = z.values()[n];
                s.values()[n] = height > level ? height : level + lm::routing_epsilon_m;
                queue.push({s.values()[n], n});
            }
        });
    }
    return s;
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
           a.max_lift_m == b.max_lift_m;
}

// What a run counts and sums, in which a count or a maximum put together wrongly
// shows though the world is the same.
void check_same_report(const lm::RunResult& a, const lm::RunResult& b) {
    CHECK(a.rock.inputs.value() == b.rock.inputs.value());
    CHECK(a.rock.outputs.value() == b.rock.outputs.value());
    CHECK(a.rock_limit_m3 == b.rock_limit_m3);
    CHECK(a.eroded_cells == b.eroded_cells);
    CHECK(a.deposited_cells == b.deposited_cells);
    CHECK(a.clamped_cells == b.clamped_cells);
    CHECK(a.river_cells == b.river_cells);
    CHECK(a.hillside_cells == b.hillside_cells);
    CHECK(a.slid_cells == b.slid_cells);
    CHECK(a.slide_sweeps == b.slide_sweeps);
    CHECK(a.full_lakes == b.full_lakes);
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

TEST_CASE("flow: lakes and flats route as with a plain queue", "[flow]") {
    const lm::BoundaryConfig open = check_config().boundary;
    for (const double step : {0.5, 20.0, 100.0}) {
        const lm::Field2D<double> z = terraced(200, step);
        const lm::DepressionFill fill = lm::fill_depressions(z, open);
        const lm::FlowRouting routing = lm::route_flow(z, fill);
        CHECK(same(routing.surface, reference_surface(z, fill)));
    }
}

TEST_CASE("parallel: threads do not change results", "[parallel]") {
    const lm::Config config = check_config();
    const double dt_s = config.time.dt_yr * lm::seconds_per_year;
    struct Results {
        lm::Field2D<double> bedrock;
        lm::FilledAndRouted together;
        // The world after a run and its report: every cell a river's, then rivers
        // and hillsides apart.
        std::vector<std::pair<lm::World, lm::RunResult>> runs;
    };
    const auto results = [&](unsigned threads) {
        const Threads set(threads);
        lm::Config large = config;
        large.map.nx = 300;
        large.map.ny = 217;
        large.geology.hard_fraction = 0.5;  // check-64's rock is uniform
        Results made{lm::generate_bedrock(large), {}, {}};
        std::vector<lm::Timing> timings;
        made.together = lm::fill_and_route(made.bedrock, large.boundary, timings);
        large.landslides = {0.05, 0.1, 0.3};  // check-64's are off
        for (const double channel_area_m2 : {0.0, 50000.0}) {
            large.erosion.channel_area_m2 = channel_area_m2;
            lm::CommandQueue commands;
            auto& [world, report] = made.runs.emplace_back(lm::generate_world(large), lm::RunResult{});
            report = lm::run(world, commands, large.boundary, large.processes(), dt_s, 3);
        }
        return made;
    };
    const Results one = results(1);
    // The two floods side by side give what the two calls give.
    const lm::DepressionFill fill = lm::fill_depressions(one.bedrock, config.boundary);
    CHECK(same(one.together.fill, fill));
    CHECK(same(one.together.routing, lm::route_flow(one.bedrock, fill)));
    CHECK(one.runs[1].second.river_cells > 0);
    CHECK(one.runs[1].second.hillside_cells > 0);
    for (const unsigned threads : {2u, 3u, 8u}) {
        const Results many = results(threads);
        CHECK(same(many.bedrock, one.bedrock));
        CHECK(same(many.together.fill, one.together.fill));
        CHECK(same(many.together.routing, one.together.routing));
        for (std::size_t k = 0; k < one.runs.size(); ++k) {
            check_same(many.runs[k].first, one.runs[k].first);
            check_same_report(many.runs[k].second, one.runs[k].second);
        }
    }
}

TEST_CASE("parallel: one bad cell is refused, whatever its chunk", "[parallel][evolution]") {
    const lm::Config config = check_config();
    constexpr int cells = 200;  // squared: two whole chunks and a part of one
    static_assert(cells * cells > 2 * lm::cells_per_task &&
                  cells * cells < 3 * lm::cells_per_task);
    const auto message = [&](unsigned threads, double bedrock_m, double sediment_m,
                             std::size_t cell) {
        const Threads set(threads);
        lm::World world = flat_world(cells, cells, 0.0);
        world.bedrock.values()[cell] = bedrock_m;
        world.sediment.values()[cell] = sediment_m;
        std::vector<lm::Timing> timings;
        try {
            lm::advance(world, config.boundary, config.processes(), lm::seconds_per_year, timings);
        } catch (const std::invalid_argument& error) {
            return std::string(error.what());
        }
        return std::string("accepted");
    };
    for (const unsigned threads : {1u, 8u}) {
        for (const std::size_t cell :
             {std::size_t{0}, 2 * lm::cells_per_task - 1, std::size_t{cells * cells - 1}}) {
            CAPTURE(threads, cell);
            CHECK(message(threads, 1.0, 1.0, cell) == "accepted");
            const std::string bad = "advance: sediment must be finite and at least 0";
            CHECK(message(threads, 1.0, -1.0, cell) == bad);
            CHECK(message(threads, 1.0, std::nan(""), cell) == bad);
            const std::string high = "advance: diffusion would overflow at these heights";
            CHECK(message(threads, 1e308, 0.0, cell) == high);
            CHECK(message(threads, -1e308, 0.0, cell) == high);
        }
    }
}
