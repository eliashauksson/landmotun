// The walks of the rivers' erosion over the active cells, with large river trees cut into
// tasks (sim/river_stack.hpp). check_step.py on a world with a tree above the size that is
// cut (tests/CMakeLists.txt) and "threads do not change results" (test_parallel.cpp) hold
// the erosion that uses them.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/rng.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/river_stack.hpp"
#include "sim/terrain.hpp"
#include "test_worlds.hpp"

using lm::detail::RiverStack;
using lm::detail::RiverTaskSizes;

namespace {

// Water leaves in the west alone, so that a few trees hold the map.
lm::FlowRouting one_sided_routing() {
    lm::World world = lm::generate_world(large_terrain_config());
    lift_above_sea(world);
    const lm::Field2D<double> ground = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    return lm::route_flow(ground, fill);
}

// About 1 in 50 cells.
lm::RawVector<std::uint8_t> some_cells(std::size_t count) {
    lm::RawVector<std::uint8_t> named(count, 0);
    lm::Xoshiro256ss rng(5);
    for (std::uint8_t& one : named) {
        one = rng.uniform01() < 0.02 ? 1 : 0;
    }
    return named;
}

constexpr RiverTaskSizes small{.split_above = 300, .branch_cells = 20, .task_cells = 100};

}  // namespace

TEST_CASE("the active cells are the named ones and all downstream, in the stack's order",
          "[sim][erosion]") {
    const lm::FlowRouting routing = one_sided_routing();
    const auto receiver = routing.receiver.values();
    const lm::RawVector<std::uint8_t> named = some_cells(receiver.size());
    lm::RawVector<std::uint8_t> expected = named;
    for (std::size_t s = routing.stack.size(); s > 0; --s) {
        const std::uint32_t c = routing.stack[s - 1];
        expected[receiver[c]] = expected[receiver[c]] != 0 || expected[c] != 0 ? 1 : 0;
    }
    std::vector<std::uint32_t> in_order;
    for (const std::uint32_t c : routing.stack) {
        if (expected[c] != 0) {
            in_order.push_back(c);
        }
    }
    REQUIRE(in_order.size() > 2 * static_cast<std::size_t>(std::ranges::count(named, 1)));
    REQUIRE(in_order.size() < receiver.size() / 2);

    for (const RiverTaskSizes& sizes : {RiverTaskSizes{}, small}) {
        const RiverStack rivers(routing, named, sizes);
        CHECK(std::ranges::equal(rivers.cells(), in_order));
        std::size_t wrong = 0;
        for (std::size_t c = 0; c < expected.size(); ++c) {
            wrong += rivers.is_active(c) == (expected[c] != 0) ? 0 : 1;
        }
        CHECK(wrong == 0);
    }
    CHECK(RiverStack(routing, lm::RawVector<std::uint8_t>(receiver.size(), 0)).cells().empty());
    CHECK_THROWS_AS(RiverStack(routing, lm::RawVector<std::uint8_t>(3, 1)), std::invalid_argument);
    CHECK_THROWS_AS(RiverStack(routing, lm::RawVector<std::uint8_t>(receiver.size(), 2)),
                    std::invalid_argument);
}

TEST_CASE("a large river tree is cut into many tasks of like size", "[sim][erosion]") {
    const lm::FlowRouting routing = one_sided_routing();
    const RiverStack rivers(routing, lm::RawVector<std::uint8_t>(routing.stack.size(), 1), small);
    std::vector<std::size_t> cells(rivers.parts(), 0);
    std::vector<std::atomic<int>> visits(rivers.cells().size());
    const auto count = [&](std::size_t part, std::size_t at, std::uint32_t c) {
        ++cells[part];
        visits[at] += rivers.cells()[at] == c ? 1 : 1000;
    };
    rivers.downstream(count);
    rivers.upstream(count);
    CHECK(std::ranges::all_of(visits, [](const auto& n) { return n == 2; }));
    // A task ends at the first trunk cell after 100 cells, and at most 20 lie between two.
    // Uncut, a piece has over 16384.
    REQUIRE(routing.pieces() < 5);
    REQUIRE(rivers.parts() > rivers.cells().size() / 200);
    // All tasks but the last of a piece hold 100 places, and a piece has one trunk.
    CHECK(rivers.parts() <= rivers.cells().size() / 100 + 2 * routing.pieces());
    std::ranges::sort(cells);
    // Twice 120, as each cell is visited twice. The trunks may be longer.
    CHECK(cells[cells.size() - 1 - routing.pieces()] <= 2 * 120);
}

TEST_CASE("the walks along rivers give the bits of one walk along the stack", "[sim][erosion]") {
    const lm::FlowRouting routing = one_sided_routing();
    const auto receiver = routing.receiver.values();
    const lm::RawVector<std::uint8_t> named = some_cells(receiver.size());
    std::vector<double> source(receiver.size(), 0.0);
    lm::Xoshiro256ss rng(9);
    for (std::size_t c = 0; c < source.size(); ++c) {
        if (named[c] != 0) {
            source[c] = std::pow(10.0, 17.0 * rng.uniform01() - 16.0);  // the order shows
        }
    }
    std::vector<double> flux = source;
    lm::RawVector<std::uint8_t> active = named;
    for (std::size_t s = routing.stack.size(); s > 0; --s) {
        const std::uint32_t c = routing.stack[s - 1];
        if (receiver[c] != c) {
            flux[receiver[c]] += flux[c];
            active[receiver[c]] = active[receiver[c]] != 0 || active[c] != 0 ? 1 : 0;
        }
    }
    std::vector<double> height(receiver.size(), 0.0);
    for (const std::uint32_t c : routing.stack) {
        height[c] = receiver[c] == c ? flux[c] : 0.7 * height[receiver[c]] + flux[c];
    }

    std::vector<double> lifted_flux = source;  // each cell passes on its height too
    for (std::size_t s = routing.stack.size(); s > 0; --s) {
        const std::uint32_t c = routing.stack[s - 1];
        if (receiver[c] != c && active[c] != 0) {
            lifted_flux[receiver[c]] += lifted_flux[c] + height[c];
        }
    }

    for (const RiverTaskSizes& sizes : {RiverTaskSizes{}, small}) {
        const RiverStack rivers(routing, named, sizes);
        std::vector<double> q = source;
        rivers.downstream([&](std::size_t, std::size_t, std::uint32_t c) {
            if (receiver[c] != c) {
                q[receiver[c]] += q[c];
            }
        });
        CHECK(q == flux);
        std::vector<double> h(receiver.size(), 0.0);
        rivers.upstream([&](std::size_t, std::size_t, std::uint32_t c) {
            h[c] = receiver[c] == c ? q[c] : 0.7 * h[receiver[c]] + q[c];
        });
        std::size_t wrong = 0;
        for (std::size_t c = 0; c < h.size(); ++c) {
            wrong += rivers.is_active(c) && h[c] != height[c] ? 1 : 0;
        }
        CHECK(wrong == 0);

        // Both in one: up from the flux of the walk before, down with the height just found.
        std::vector<double> both_h(receiver.size(), 0.0);
        std::vector<double> both_q = source;
        rivers.up_and_down(
            [&](std::size_t, std::size_t at) {
                const std::uint32_t c = rivers.cells()[at];
                both_h[c] = receiver[c] == c ? flux[c] : 0.7 * both_h[receiver[c]] + flux[c];
            },
            [&](std::size_t, std::size_t at) {
                const std::uint32_t c = rivers.cells()[at];
                if (receiver[c] != c) {
                    both_q[receiver[c]] += both_q[c] + both_h[c];
                }
            });
        CHECK(both_h == h);
        CHECK(both_q == lifted_flux);
    }
}
