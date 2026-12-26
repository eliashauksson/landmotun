#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include "core/parallel.hpp"
#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

namespace {

constexpr lm::EdgeKind outlet = lm::EdgeKind::outlet;
constexpr lm::EdgeKind closed = lm::EdgeKind::closed;
// west, east, south, north
constexpr lm::BoundaryConfig all_open{outlet, outlet, outlet, outlet};
constexpr lm::BoundaryConfig only_west{outlet, closed, closed, closed};
constexpr lm::BoundaryConfig only_east{closed, outlet, closed, closed};
constexpr lm::BoundaryConfig only_south{closed, closed, outlet, closed};
constexpr lm::BoundaryConfig only_north{closed, closed, closed, outlet};
constexpr lm::BoundaryConfig west_and_south{outlet, closed, outlet, closed};

constexpr double eps = lm::routing_epsilon_m;

using Rows = std::vector<std::vector<double>>;
using Indices = std::vector<std::uint32_t>;

// rows are written north first, as on a map: rows.front() is j = ny - 1.
lm::Field2D<double> grid(const Rows& rows, double dx_m = 10.0) {
    const int nx = static_cast<int>(rows.front().size());
    const int ny = static_cast<int>(rows.size());
    lm::Field2D<double> z(nx, ny, dx_m);
    for (int j = 0; j < ny; ++j) {
        const auto& row = rows[static_cast<std::size_t>(ny - 1 - j)];
        REQUIRE(static_cast<int>(row.size()) == nx);
        for (int i = 0; i < nx; ++i) {
            z(i, j) = row[static_cast<std::size_t>(i)];
        }
    }
    return z;
}

lm::FlowRouting route(const lm::Field2D<double>& z, const lm::BoundaryConfig& boundary) {
    return lm::route_flow(z, lm::fill_depressions(z, boundary));
}

std::uint32_t index_of(const lm::Field2D<double>& z, int i, int j) {
    return static_cast<std::uint32_t>(z.index(i, j));
}

// The cells water passes from k, k first and the root it ends at last. Fails the
// test if it does not end.
Indices path_from(const lm::FlowRouting& routing, std::uint32_t k) {
    const auto receiver = routing.receiver.values();
    Indices path{k};
    while (receiver[path.back()] != path.back()) {
        REQUIRE(path.size() < receiver.size());
        path.push_back(receiver[path.back()]);
    }
    return path;
}

bool contains(const Indices& cells, std::uint32_t k) {
    return std::find(cells.begin(), cells.end(), k) != cells.end();
}

template <typename A, typename B>
bool same(const A& a, const B& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end());
}

// The up to 8 neighbours of cell k, in increasing index order.
Indices neighbours_of(const lm::Field2D<double>& z, std::uint32_t k) {
    const int ci = static_cast<int>(k) % z.nx();
    const int cj = static_cast<int>(k) / z.nx();
    Indices result;
    for (int j = cj - 1; j <= cj + 1; ++j) {
        for (int i = ci - 1; i <= ci + 1; ++i) {
            if ((i != ci || j != cj) && z.in_bounds(i, j)) {
                result.push_back(index_of(z, i, j));
            }
        }
    }
    return result;
}

// The routing surface the slow way, with no queue: start every cell that is not
// base level at infinity, and set cells from their lowest neighbour (the ground
// if it is above it, else that plus epsilon) until none changes.
std::vector<double> relaxed_routing_surface(const lm::Field2D<double>& z,
                                            const lm::DepressionFill& fill) {
    const auto base = fill.base_level.values();
    std::vector<double> s(z.size(), std::numeric_limits<double>::infinity());
    for (std::size_t k = 0; k < z.size(); ++k) {
        if (base[k] != 0) {
            s[k] = fill.filled.values()[k];
        }
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::uint32_t k = 0; k < s.size(); ++k) {
            if (base[k] != 0) {
                continue;
            }
            double lowest = std::numeric_limits<double>::infinity();
            for (const std::uint32_t n : neighbours_of(z, k)) {
                lowest = std::min(lowest, s[n]);
            }
            const double ground = z.values()[k];
            const double next = ground > lowest ? ground : lowest + eps;
            if (next < s[k]) {
                s[k] = next;
                changed = true;
            }
        }
    }
    return s;
}

// A cell and then, for each donor in index order, that donor's tree: the stack
// as Braun & Willett write it, with recursion. For small grids only.
void add_tree(const std::vector<Indices>& donors, std::uint32_t k, Indices& stack) {
    stack.push_back(k);
    for (const std::uint32_t d : donors[k]) {
        add_tree(donors, d, stack);
    }
}

}  // namespace

TEST_CASE("flow: every rule holds on generated terrain", "[flow]") {
    lm::Config config;
    config.map = {6400.0, 64, 64};
    std::size_t sea_cells = 0;
    std::size_t lake_cells = 0;
    for (const std::uint64_t seed : {1U, 2U, 3U}) {
        config.terrain = {seed, 1600.0, 400.0, 5, 2.0, 0.5};
        const lm::Field2D<double> z = lm::generate_world(config).elevation();
        for (const lm::BoundaryConfig& boundary : {all_open, only_west, only_north}) {
            CAPTURE(seed);
            const lm::DepressionFill fill = lm::fill_depressions(z, boundary);
            const lm::FlowRouting routing = lm::route_flow(z, fill);
            const auto s = routing.surface.values();
            const auto receiver = routing.receiver.values();
            const auto count = static_cast<std::uint32_t>(z.size());
            lake_cells += lm::summarise_lakes(fill).cells;

            CHECK(same(s, relaxed_routing_surface(z, fill)));

            std::vector<Indices> donors(count);
            double largest_lift = 0.0;
            std::size_t wrong_surface = 0;
            std::size_t wrong_receiver = 0;
            std::size_t not_ending_at_base = 0;
            for (std::uint32_t k = 0; k < count; ++k) {
                sea_cells += fill.sea.values()[k];
                const bool base = fill.base_level.values()[k] != 0;
                const double filled = fill.filled.values()[k];
                largest_lift = std::max(largest_lift, s[k] - filled);
                wrong_surface += s[k] < filled || (base && s[k] != filled);
                if (fill.base_level.values()[path_from(routing, k).back()] == 0) {
                    ++not_ending_at_base;
                }
                if (base) {
                    wrong_receiver += receiver[k] != k;
                    continue;
                }
                if (receiver[k] == k || !(s[receiver[k]] < s[k])) {
                    ++wrong_receiver;
                    continue;
                }
                donors[receiver[k]].push_back(k);

                // The first of the steepest neighbours.
                const auto slope = [&](std::uint32_t n) {
                    const int nx = z.nx();
                    const int di = std::abs(static_cast<int>(n) % nx - static_cast<int>(k) % nx);
                    const int dj = std::abs(static_cast<int>(n) / nx - static_cast<int>(k) / nx);
                    const double d = di + dj == 2 ? std::sqrt(2.0) * z.dx() : z.dx();
                    return (s[k] - s[n]) / d;
                };
                std::uint32_t best = k;
                for (const std::uint32_t n : neighbours_of(z, k)) {
                    if (s[n] < s[k] && (best == k || slope(n) > slope(best))) {
                        best = n;
                    }
                }
                wrong_receiver += receiver[k] != best;
            }
            CHECK(wrong_surface == 0);
            CHECK(wrong_receiver == 0);
            CHECK(not_ending_at_base == 0);
            CHECK(routing.max_lift_m == largest_lift);

            REQUIRE(routing.donor_start.size() == std::size_t{count} + 1);
            CHECK(routing.donor_start.front() == 0);
            CHECK(routing.donor_start.back() == routing.donors.size());
            std::size_t wrong_donors = 0;
            Indices expected_stack;
            for (std::uint32_t k = 0; k < count; ++k) {
                const Indices listed(routing.donors.begin() + routing.donor_start[k],
                                     routing.donors.begin() + routing.donor_start[k + 1]);
                wrong_donors += listed != donors[k];
                if (receiver[k] == k) {
                    add_tree(donors, k, expected_stack);
                }
            }
            CHECK(wrong_donors == 0);
            CHECK(routing.stack == expected_stack);

            // What the stack is for: each cell once, after its receiver.
            REQUIRE(routing.stack.size() == count);
            std::vector<std::uint32_t> position(count, count);
            for (std::uint32_t at = 0; at < count; ++at) {
                REQUIRE(routing.stack[at] < count);
                REQUIRE(position[routing.stack[at]] == count);
                position[routing.stack[at]] = at;
            }
            std::size_t before_receiver = 0;
            for (std::uint32_t k = 0; k < count; ++k) {
                before_receiver += receiver[k] != k && position[k] <= position[receiver[k]];
            }
            CHECK(before_receiver == 0);
        }
    }
    // The terrain must exercise both sea and lakes.
    CHECK(sea_cells > 0);
    CHECK(lake_cells > 0);
}

TEST_CASE("flow: the stack's pieces are whole trees of at least a task's cells", "[flow]") {
    const lm::Config config = large_terrain_config();
    const lm::FlowRouting routing = route(lm::generate_world(config).elevation(), config.boundary);
    const auto receiver = routing.receiver.values();
    const Indices& cuts = routing.stack_cuts;
    REQUIRE(routing.pieces() >= 2);
    CHECK(cuts.front() == 0);
    CHECK(cuts.back() == routing.stack.size());
    std::vector<std::size_t> piece_of(routing.stack.size());
    Indices joined;
    for (std::size_t i = 0; i < routing.pieces(); ++i) {
        const auto piece = routing.piece(i);
        REQUIRE_FALSE(piece.empty());
        CHECK(receiver[piece.front()] == piece.front());
        CHECK((i + 1 == routing.pieces() || piece.size() >= lm::cells_per_task));
        for (const std::uint32_t c : piece) {
            piece_of[c] = i;
            joined.push_back(c);
        }
    }
    CHECK(joined == routing.stack);
    std::size_t in_other_piece = 0;
    for (std::size_t c = 0; c < receiver.size(); ++c) {
        in_other_piece += piece_of[receiver[c]] != piece_of[c] ? 1 : 0;
    }
    CHECK(in_other_piece == 0);

    // Without cuts, as in a routing put together by hand, all is one piece.
    lm::FlowRouting by_hand;
    by_hand.stack = {2, 0, 1};
    REQUIRE(by_hand.pieces() == 1);
    CHECK(std::ranges::equal(by_hand.piece(0), by_hand.stack));
}

TEST_CASE("flow: a plane tilted east drains west", "[flow]") {
    const lm::Field2D<double> z = grid({{1, 2, 3, 4}, {1, 2, 3, 4}, {1, 2, 3, 4}});
    const lm::FlowRouting routing = route(z, only_west);
    for (int j = 0; j < z.ny(); ++j) {
        CHECK(routing.receiver(0, j) == index_of(z, 0, j));
        for (int i = 1; i < z.nx(); ++i) {
            CHECK(routing.receiver(i, j) == index_of(z, i - 1, j));
        }
    }
    // Nothing is flat, so epsilon adds nothing.
    CHECK(routing.max_lift_m == 0.0);
    CHECK(same(routing.surface.values(), z.values()));
}

TEST_CASE("flow: a plane tilted north-east drains south-west", "[flow]") {
    const lm::Field2D<double> z = grid({{3, 4, 5, 6}, {2, 3, 4, 5}, {1, 2, 3, 4}});
    const lm::FlowRouting routing = route(z, west_and_south);
    for (int j = 1; j < z.ny(); ++j) {
        for (int i = 1; i < z.nx(); ++i) {
            CHECK(routing.receiver(i, j) == index_of(z, i - 1, j - 1));
        }
    }
    CHECK(routing.max_lift_m == 0.0);
}

TEST_CASE("flow: diagonal distances are longer by the square root of 2", "[flow]") {
    for (const double dx : {0.25, 1.0, 1000.0}) {
        CAPTURE(dx);
        // Centre 10. West drops 1; a diagonal neighbour drops 1.3 or 1.5.
        const auto receiver_of_centre = [dx](const Rows& rows) {
            return route(grid(rows, dx), all_open).receiver(1, 1);
        };
        CHECK(receiver_of_centre({{20, 20, 20}, {9, 10, 20}, {8.7, 20, 20}}) == 3);
        CHECK(receiver_of_centre({{20, 20, 20}, {9, 10, 20}, {8.5, 20, 20}}) == 0);
        CHECK(receiver_of_centre({{20, 20, 8.7}, {9, 10, 20}, {20, 20, 20}}) == 3);
        CHECK(receiver_of_centre({{20, 20, 8.5}, {9, 10, 20}, {20, 20, 20}}) == 8);
    }
}

TEST_CASE("flow: diagonals on a grid two cells wide", "[flow]") {
    // Cell 3 can reach 0 (diagonal, drop 1.3) and 1 (straight, drop 1).
    CHECK(route(grid({{20, 10}, {8.7, 9}}), only_south).receiver(1, 1) == 1);
    // Cell 2 can reach 0 (straight, drop 1) and 1 (diagonal, drop 1.3).
    CHECK(route(grid({{10, 20}, {9, 8.7}}), only_south).receiver(0, 1) == 0);
}

TEST_CASE("flow: equal slopes go to the lowest index", "[flow]") {
    const auto receiver_of_centre = [](const Rows& rows) {
        return route(grid(rows), all_open).receiver(1, 1);
    };
    CHECK(receiver_of_centre({{20, 20, 20}, {9, 10, 9}, {20, 20, 20}}) == 3);   // west, east
    CHECK(receiver_of_centre({{20, 20, 20}, {9, 10, 20}, {20, 9, 20}}) == 1);   // south, west
    CHECK(receiver_of_centre({{20, 20, 9}, {20, 10, 20}, {9, 20, 20}}) == 0);   // two diagonals
    CHECK(receiver_of_centre({{20, 9, 20}, {20, 10, 9}, {20, 20, 20}}) == 5);   // east, north
}

TEST_CASE("flow: a plateau drains through its one exit", "[flow]") {
    const lm::Field2D<double> z = grid({{9, 9, 9, 9, 9},  //
                                        {9, 5, 5, 5, 9},
                                        {1, 5, 5, 5, 9},
                                        {9, 5, 5, 5, 9},
                                        {9, 9, 9, 9, 9}});
    const lm::FlowRouting routing = route(z, all_open);
    for (int j = 1; j <= 3; ++j) {
        // The first column is higher than the exit, so it keeps its ground; each
        // column further from the exit is epsilon above the one before.
        CHECK(routing.surface(1, j) == 5.0);
        CHECK(routing.surface(2, j) == 5.0 + eps);
        CHECK(routing.surface(3, j) == (5.0 + eps) + eps);
        for (int i = 1; i <= 3; ++i) {
            CHECK(path_from(routing, index_of(z, i, j)).back() == index_of(z, 0, 2));
        }
    }
    CHECK(routing.max_lift_m == ((5.0 + eps) + eps) - 5.0);
}

TEST_CASE("flow: a filled lake drains over its spill cell", "[flow]") {
    const lm::Field2D<double> z = grid({{9, 9, 9, 9, 9},  //
                                        {9, 3, 3, 9, 9},
                                        {9, 3, 2, 5, 4},
                                        {9, 3, 3, 9, 9},
                                        {9, 9, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    const lm::FlowRouting routing = lm::route_flow(z, fill);
    CHECK(lm::summarise_lakes(fill).cells == 6);
    for (int j = 1; j <= 3; ++j) {
        for (int i = 1; i <= 2; ++i) {
            CAPTURE(i, j);
            const Indices path = path_from(routing, index_of(z, i, j));
            CHECK(contains(path, index_of(z, 3, 2)));
            CHECK(path.back() == index_of(z, 4, 2));
        }
    }
}

TEST_CASE("flow: closed edges send water to the open edge", "[flow]") {
    // The ground falls to the west, but only the east edge lets water out.
    const lm::Field2D<double> z = grid({{1, 2, 3, 4, 5}, {1, 2, 3, 4, 5}, {1, 2, 3, 4, 5}});
    const lm::FlowRouting routing = route(z, only_east);
    for (std::uint32_t k = 0; k < z.size(); ++k) {
        CHECK(path_from(routing, k).back() % 5 == 4);
    }
}

TEST_CASE("flow: a cut-off basin below sea level drains like a lake", "[flow]") {
    const lm::Field2D<double> z = grid({{9, 9, 9, 9, 9},  //
                                        {9, -3, -4, 9, 9},
                                        {9, -2, -3, 2, 1},
                                        {9, 9, 9, 9, 9}});
    const lm::FlowRouting routing = route(z, all_open);
    for (int j = 1; j <= 2; ++j) {
        for (int i = 1; i <= 2; ++i) {
            CAPTURE(i, j);
            CHECK(routing.surface(i, j) > 2.0);
            CHECK(path_from(routing, index_of(z, i, j)).back() == index_of(z, 4, 1));
        }
    }
}

TEST_CASE("flow: sea cells are where flow ends", "[flow]") {
    // The sea reaches one cell in from the west edge.
    const lm::Field2D<double> z = grid({{9, 9, 9, 9}, {-1, -1, 2, 9}, {9, 9, 9, 9}});
    const lm::FlowRouting routing = route(z, only_west);
    CHECK(routing.receiver(0, 1) == index_of(z, 0, 1));
    CHECK(routing.receiver(1, 1) == index_of(z, 1, 1));
    CHECK(routing.receiver(2, 1) == index_of(z, 1, 1));
    CHECK(routing.surface(0, 1) == 0.0);
    CHECK(routing.surface(1, 1) == 0.0);
}

TEST_CASE("flow: a sea at -60 m is where flow ends", "[flow]") {
    // Two cells of sea, land at -50, a ridge at 20 and behind it a pit that is cut off.
    const lm::Field2D<double> z = grid({{-130, -110, -50, 20, -100, -40, 30}});
    const lm::DepressionFill fill = lm::fill_depressions(z, only_west, -60.0);
    const lm::FlowRouting routing = lm::route_flow(z, fill);
    // Epsilon adds height only in the lake.
    CHECK(same(routing.surface.values(),
               std::vector<double>{-60, -60, -50, 20, 20.0 + eps, (20.0 + eps) + eps, 30}));
    CHECK(routing.max_lift_m == ((20.0 + eps) + eps) - 20.0);
    // Each sea cell is its own receiver, and all land drains towards the sea.
    CHECK(same(routing.receiver.values(), Indices{0, 1, 1, 2, 3, 4, 5}));

    // The two in one call have the same level.
    std::vector<lm::Timing> timings;
    const lm::FilledAndRouted both = lm::fill_and_route(z, only_west, -60.0, timings);
    CHECK(both.fill.sea_level_m == -60.0);
    CHECK(same(both.fill.sea.values(), fill.sea.values()));
    CHECK(same(both.fill.filled.values(), fill.filled.values()));
    CHECK(same(both.fill.lake_depth.values(), fill.lake_depth.values()));
    CHECK(same(both.routing.surface.values(), routing.surface.values()));
    CHECK(same(both.routing.receiver.values(), routing.receiver.values()));
}

TEST_CASE("flow: an all-sea map", "[flow]") {
    const lm::Field2D<double> z(5, 4, 10.0, 0.0, 0.0, -3.0);
    const lm::FlowRouting routing = route(z, only_south);
    for (std::uint32_t k = 0; k < z.size(); ++k) {
        CHECK(routing.receiver.values()[k] == k);
        CHECK(routing.surface.values()[k] == 0.0);
        CHECK(routing.stack[k] == k);
    }
    CHECK(routing.donors.empty());
    CHECK(routing.max_lift_m == 0.0);
}

TEST_CASE("flow: ground less than epsilon above a flat keeps its height", "[flow]") {
    const double barely = 2.0 + eps / 2.0;
    const lm::FlowRouting routing = route(grid({{1, 2, barely}}), only_west);
    CHECK(routing.surface(2, 0) == barely);
    CHECK(routing.receiver(2, 0) == 1);
}

TEST_CASE("flow: a drop too small to give a slope still drains", "[flow]") {
    // The two smallest positive doubles: their difference over 10 m is 0.
    const double tiny = std::numeric_limits<double>::denorm_min();
    const lm::FlowRouting routing = route(grid({{tiny, 2 * tiny}}), only_west);
    CHECK(routing.receiver(1, 0) == 0);
}

TEST_CASE("flow: a long river does not overflow the call stack", "[flow]") {
    const int cells = 200000;
    lm::Field2D<double> z(1, cells, 1.0);
    for (int j = 0; j < cells; ++j) {
        z(0, j) = j + 1;
    }
    const lm::FlowRouting routing = route(z, only_south);
    REQUIRE(routing.stack.size() == static_cast<std::size_t>(cells));
    std::size_t out_of_place = 0;
    for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(cells); ++k) {
        out_of_place += routing.stack[k] != k;
        out_of_place += routing.receiver.values()[k] != (k == 0 ? 0 : k - 1);
    }
    CHECK(out_of_place == 0);
}

TEST_CASE("flow: single rows and columns", "[flow]") {
    const lm::FlowRouting row = route(grid({{3, 1, 2}}), only_east);
    CHECK(same(row.receiver.values(), Indices{1, 2, 2}));
    CHECK(row.stack == Indices{2, 1, 0});
    const lm::FlowRouting column = route(grid({{3}, {1}, {2}}), only_south);
    CHECK(same(column.receiver.values(), Indices{0, 0, 1}));
    CHECK(column.stack == Indices{0, 1, 2});
    const lm::FlowRouting one = route(grid({{7}}), only_north);
    CHECK(one.stack == Indices{0});
    CHECK(one.donor_start == Indices{0, 0});
}

TEST_CASE("flow: routing the same ground twice gives the same result", "[flow]") {
    lm::Config config;
    config.map = {6400.0, 64, 64};
    config.terrain = {1, 1600.0, 400.0, 5, 2.0, 0.5};
    const lm::Field2D<double> z = lm::generate_world(config).elevation();
    const lm::FlowRouting first = route(z, all_open);
    const lm::FlowRouting second = route(z, all_open);
    CHECK(same(first.surface.values(), second.surface.values()));
    CHECK(same(first.receiver.values(), second.receiver.values()));
    CHECK(first.donor_start == second.donor_start);
    CHECK(first.donors == second.donors);
    CHECK(first.stack == second.stack);
    CHECK(first.max_lift_m == second.max_lift_m);
}

TEST_CASE("flow: the result is on the terrain's grid", "[flow]") {
    const lm::Field2D<double> z(3, 5, 25.0, -100.0, 40.0, 1.0);
    const lm::FlowRouting routing = route(z, all_open);
    CHECK(routing.surface.nx() == 3);
    CHECK(routing.receiver.ny() == 5);
    CHECK(routing.surface.dx() == 25.0);
    CHECK(routing.receiver.origin_x() == -100.0);
    CHECK(routing.surface.origin_y() == 40.0);
}

TEST_CASE("flow: bad input is rejected", "[flow]") {
    const lm::Field2D<double> good(3, 3, 10.0, 0.0, 0.0, 5.0);
    const lm::DepressionFill fill = lm::fill_depressions(good, all_open);
    CHECK_THROWS_AS(lm::route_flow(lm::Field2D<double>{}, fill), std::invalid_argument);
    for (const lm::Field2D<double>& other :
         {lm::Field2D<double>(4, 3, 10.0), lm::Field2D<double>(3, 4, 10.0),
          lm::Field2D<double>(3, 3, 20.0), lm::Field2D<double>(3, 3, 10.0, 1.0),
          lm::Field2D<double>(3, 3, 10.0, 0.0, 1.0)}) {
        CHECK_THROWS_AS(lm::route_flow(other, fill), std::invalid_argument);
    }
    for (const double bad : {std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(),
                             -std::numeric_limits<double>::infinity()}) {
        lm::Field2D<double> z = good;
        z(2, 1) = bad;
        CHECK_THROWS_AS(lm::route_flow(z, fill), std::invalid_argument);
    }
    lm::DepressionFill no_base = fill;
    no_base.base_level.fill(0);
    CHECK_THROWS_AS(lm::route_flow(good, no_base), std::invalid_argument);
    // At 1e12 m, doubles are further apart than twice epsilon.
    const lm::Field2D<double> huge(3, 1, 10.0, 0.0, 0.0, 1e12);
    CHECK_THROWS_AS(route(huge, only_west), std::invalid_argument);
    CHECK_THROWS_WITH(route(huge, only_west),
                      "route_flow: the heights are too large for routing_epsilon_m");
}

TEST_CASE("flow: directions name the neighbour the receiver is", "[flow]") {
    using enum lm::FlowDirection;
    // The middle cell of 3 x 3 is index 4. Receivers by index, south row first.
    const lm::FlowDirection expected[9] = {south_west, south, south_east,
                                           west,       none,  east,
                                           north_west, north, north_east};
    const char* const names[9] = {"south-west", "south", "south-east", "west", "none",
                                  "east",       "north-west", "north", "north-east"};
    lm::Field2D<std::uint32_t> receiver(3, 3, 10.0);
    for (std::uint32_t to = 0; to < 9; ++to) {
        receiver(1, 1) = to;
        CAPTURE(to);
        CHECK(lm::flow_direction(receiver, 1, 1) == expected[to]);
        CHECK(std::string(lm::flow_direction_name(expected[to])) == names[to]);
    }
}

TEST_CASE("flow: directions on routed ground point to the receiver", "[flow]") {
    // A plane rising to the east and north drains south-west to its open edges.
    lm::Field2D<double> z(6, 5, 10.0);
    for (int j = 0; j < 5; ++j) {
        for (int i = 0; i < 6; ++i) {
            z(i, j) = 100.0 + 2.0 * i + 2.0 * j;
        }
    }
    const lm::FlowRouting routing = route(z, west_and_south);
    CHECK(lm::flow_direction(routing.receiver, 3, 3) == lm::FlowDirection::south_west);
    CHECK(lm::flow_direction(routing.receiver, 0, 3) == lm::FlowDirection::none);
    CHECK(lm::flow_direction(routing.receiver, 3, 0) == lm::FlowDirection::none);
}

TEST_CASE("flow: a receiver that is not a neighbour has no direction", "[flow]") {
    lm::Field2D<std::uint32_t> receiver(4, 3, 10.0);
    receiver(3, 0) = 4;  // cell (0, 1): next in index order, but across the map
    CHECK_THROWS_AS(lm::flow_direction(receiver, 3, 0), std::invalid_argument);
    receiver(0, 0) = 2;  // two columns away
    CHECK_THROWS_AS(lm::flow_direction(receiver, 0, 0), std::invalid_argument);
    receiver(1, 1) = 12;  // outside the grid
    CHECK_THROWS_AS(lm::flow_direction(receiver, 1, 1), std::invalid_argument);
}

TEST_CASE("flow: the routing fields survive a snapshot", "[flow]") {
    lm::Config config;
    config.map = {6400.0, 64, 48};  // not square, so a swapped index would show
    config.terrain = {1, 1600.0, 400.0, 5, 2.0, 0.5};
    config.boundary = only_west;
    const lm::World world = lm::generate_world(config);
    const lm::DepressionFill fill = lm::fill_depressions(world.bedrock, config.boundary);
    const lm::FlowRouting routing = lm::route_flow(world.bedrock, fill);

    lm::Snapshot snapshot = lm::to_snapshot(world, lm::format_config(config, ""));
    lm::add_routing_fields(snapshot, fill, routing);
    const std::filesystem::path path =
        std::filesystem::path(LM_TEST_TMP_DIR) / "routing_fields.lmsnap";
    lm::write_snapshot(path, snapshot);
    const lm::Snapshot read = lm::read_snapshot(path);

    const lm::Field2D<double>* filled = read.find("filled_m");
    const lm::Field2D<double>* surface = read.find("routing_surface_m");
    const lm::Field2D<double>* receiver = read.find("receiver_index");
    REQUIRE(filled != nullptr);
    REQUIRE(surface != nullptr);
    REQUIRE(receiver != nullptr);
    CHECK(same(filled->values(), fill.filled.values()));
    CHECK(same(surface->values(), routing.surface.values()));
    std::size_t different = 0;
    for (std::size_t k = 0; k < world.bedrock.size(); ++k) {
        different += receiver->values()[k] != static_cast<double>(routing.receiver.values()[k]);
    }
    CHECK(different == 0);
    CHECK(lm::world_from_snapshot(read, {}).world.bedrock.size() == world.bedrock.size());

    // Either input on another grid is refused, and nothing is added.
    const lm::Field2D<double> other_z(8, 8, 100.0, 0.0, 0.0, 5.0);
    const lm::DepressionFill other_fill = lm::fill_depressions(other_z, all_open);
    const lm::FlowRouting other_routing = lm::route_flow(other_z, other_fill);
    lm::Snapshot target = lm::to_snapshot(world, "");
    const std::size_t fields = target.fields.size();
    CHECK_THROWS_AS(lm::add_routing_fields(target, other_fill, routing), std::invalid_argument);
    CHECK_THROWS_AS(lm::add_routing_fields(target, fill, other_routing), std::invalid_argument);
    CHECK(target.fields.size() == fields);
}
