// The floors of valleys (sim/floors.hpp, S56). Their bits are checked against a second
// version by tools/python/check_step.py; here, that the widths follow the published laws, that
// neither the grid nor the step shows in them, and what they must lead to.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/river_shape.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/floors.hpp"
#include "sim/lakes.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
using lm::World;

namespace {

// The rates and the belt of the runs of milestone M4e.
constexpr lm::ValleyFloorConfig real_floors{3.4e-10, 1.2e-10, 321.0};

enum class Along { row, column, diagonal };

// A straight valley 4 km wide and long, whose walls are an exact V of slope 0.3 with the river
// at its bottom, and THE NEW WIDTHS alone on it: every step cuts cut_m_per_yr, and the
// rivers' area is made up.
struct Valley {
    double dx;
    Along along;
    double river_area_m2;
    double cut_m_per_yr;
    int shift = 0;  // cells from the middle to the river of a row, in j
    int cells = static_cast<int>(4000.0 / dx) + 1;
    lm::Field2D<double> h{cells, cells, dx};
    lm::GroundWater water{};
    std::vector<std::uint8_t> river{};
    lm::Field2D<double> width{};
    lm::Field2D<double> cut{};

    // The cell of the river at the middle of the map.
    std::size_t middle() const { return h.index(cells / 2, cells / 2 + shift); }

    // Cells from the river's line, at right angles to it.
    double off(int i, int j) const {
        switch (along) {
            case Along::row: return std::abs(j - cells / 2 - shift);
            case Along::column: return std::abs(i - cells / 2);
            case Along::diagonal: return std::abs(i - j) * std::numbers::sqrt2 / 2.0;
        }
        return 0.0;
    }

    void dig() {
        // A fall along the river, the same on both of its sides.
        const double fall = 1e-3 * dx;
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                const double way = along == Along::row      ? i
                                   : along == Along::column ? j
                                                            : (i + j) / std::numbers::sqrt2;
                h(i, j) = 100.0 + 0.3 * off(i, j) * dx + fall * way;
            }
        }
        std::vector<lm::Timing> timings;
        water = lm::ground_water(h, all_outlet, 0.0, 1.0, timings);
        river.assign(h.size(), 0);
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                const std::size_t c = h.index(i, j);
                const bool wet = off(i, j) == 0.0;
                river[c] = wet && !water.fill.holds_level(c) ? 1 : 0;
                water.drainage.area_m2.values()[c] = wet ? river_area_m2 : 1e4;
                water.drainage.discharge_m3_s.values()[c] =
                    water.drainage.area_m2.values()[c] * water.discharge_per_m2();
            }
        }
    }

    lm::FloorCells cover(lm::RiverCells& cover_cells) const {
        cover_cells = {river, 0, 0};
        return lm::cover_floors(width, water.fill, water.routing, water.drainage, cover_cells);
    }

    void step(double dt_yr, int steps = 1) {
        const lm::Field2D<double> nothing(cells, cells, dx);
        const lm::Geology uniform;
        lm::Field2D<double> h_up = h;
        for (double& z : h_up.values()) {
            z += cut_m_per_yr * dt_yr;
        }
        for (int done = 0; done < steps; ++done) {
            lm::RiverCells with_floors;
            const lm::FloorCells covered = cover(with_floors);
            const lm::FloorWidths grown = lm::grow_floors(
                {real_floors, dt_yr}, width, cut, {h, h_up, h, nothing, uniform}, water.fill,
                water.routing, water.drainage, with_floors.river, covered);
            width = grown.width_m;
            cut = grown.cut_m_per_yr;
        }
    }

    double middle_width() const { return width.values()[middle()]; }
};

Valley valley(double dx, Along along, double river_area_m2, double cut_m_per_yr, int shift = 0) {
    Valley made{dx, along, river_area_m2, cut_m_per_yr, shift};
    made.dig();
    return made;
}

// Rivers that widen their floors fast enough to cover many cells, with everything else of a
// step: gravel, rock layers, creep, slides and fans in lakes.
lm::Processes all_with_floors(double channel_area_m2 = 2e5, double g = 1.0) {
    lm::ErosionConfig erosion = with_channels(one_material(5e-5, 0.5, 1.0, g), channel_area_m2);
    erosion.k_sediment = 1e-4;
    erosion.gravel_scale_m = 1.0;
    lm::Processes processes = with_lake_fans(everything(erosion));
    processes.floors = {1e-6, 3e-7, 2000.0};
    return processes;
}

// A valley 4 km wide that falls west with this slope, in ground that rises `rise` m a year.
// Its walls are those of a V to begin with.
World straight_valley(double dx, double length_m, double slope, double rise) {
    const int across = static_cast<int>(4000.0 / dx) + 1;
    World world = flat_world(static_cast<int>(length_m / dx), across, 0.0, dx);
    for (int j = 0; j < across; ++j) {
        for (int i = 0; i < world.bedrock.nx(); ++i) {
            world.bedrock(i, j) = 100.0 + 0.1 * std::abs(j - across / 2) * dx + slope * i * dx;
        }
    }
    world.forcing = {rise, 1.0};
    return world;
}

double median(std::vector<double> values) {
    REQUIRE_FALSE(values.empty());
    std::ranges::sort(values);
    return values[values.size() / 2];
}

}  // namespace

TEST_CASE("a valley floor settles at Turowski's width", "[sim][floors][analytic]") {
    // Turowski et al. 2024, Eq. 15 with nothing off the walls, for q_L 0.02 m^2/yr and a
    // belt of 400 m: 20 ln 21 and 200 ln 3, worked out by hand.
    CHECK(lm::settled_extra_m(0.02, 400.0, 1e-3) == Approx(60.89044875446846).epsilon(1e-14));
    CHECK(lm::settled_extra_m(0.02, 400.0, 1e-4) == Approx(219.72245773362198).epsilon(1e-14));
    // Without a cut, or on a rising bed, the belt.
    CHECK(lm::settled_extra_m(0.02, 400.0, 0.0) == Approx(400.0).epsilon(1e-7));
    CHECK(lm::settled_extra_m(0.02, 400.0, -0.01) == lm::settled_extra_m(0.02, 400.0, 0.0));
    // A very fast cut leaves the river's own width.
    CHECK(lm::settled_extra_m(0.02, 400.0, 1e3) < 1e-3);
    // Never wider than the belt, and narrower the faster the cut.
    double before = 400.0;
    for (double cut = 1e-9; cut < 10.0; cut *= 3.0) {
        const double x = lm::settled_extra_m(0.02, 400.0, cut);
        CHECK(x < before);
        before = x;
    }
}

TEST_CASE("a valley floor grows along its exact solution, whatever the steps",
          "[sim][floors][analytic]") {
    constexpr double settled = 60.0;
    constexpr double q_l = 0.02;
    constexpr double belt = 400.0;
    constexpr double wall = 2.0;
    const auto after = [&](double x, double years) {
        return lm::approach_extra_m(x, settled, years, q_l, belt, wall);
    };
    // 60 (1 - exp(-10^4 * 0.02 / (400 * 2))), by hand.
    const double one = after(0.0, 10'000.0);
    CHECK(one == Approx(13.271953015715706).epsilon(1e-14));
    const auto in_steps = [&](const std::vector<double>& steps) {
        double x = 0.0;
        double years = 0.0;
        for (const double step : steps) {
            x = after(x, step);
            years += step;
        }
        REQUIRE(years == 10'000.0);
        return x;
    };
    CHECK(std::abs(in_steps(std::vector<double>(10, 1000.0)) - one) < 1e-12 * one);
    CHECK(std::abs(in_steps(std::vector<double>(100, 100.0)) - one) < 1e-12 * one);
    CHECK(std::abs(in_steps({1.0, 4999.0, 30.0, 970.0, 2500.0, 0.5, 1499.5}) - one) <
          1e-12 * one);
    // A floor narrows at once.
    CHECK(after(60.0, 1.0) == settled);
    CHECK(after(300.0, 1.0) == settled);
}

TEST_CASE("a straight valley's floor is as wide along a row, a column and a diagonal",
          "[sim][floors]") {
    struct River {
        double area_m2;
        double cut_m_per_yr;
    };
    for (const auto& [area, cut] : {River{5e7, 5e-4}, River{2e8, 5e-4}, River{1e9, 1e-3}}) {
        for (const double dx : {200.0, 100.0, 50.0}) {
            CAPTURE(area, dx);
            Valley row = valley(dx, Along::row, area, cut);
            Valley column = valley(dx, Along::column, area, cut);
            Valley diagonal = valley(dx, Along::diagonal, area, cut);
            for (Valley* one : {&row, &column, &diagonal}) {
                one->step(1000.0, 20);
            }
            CHECK(row.middle_width() > 1.2 * lm::river_width_m(area / year));
            CHECK(std::abs(column.middle_width() - row.middle_width()) < 1e-9);
            CHECK(std::abs(diagonal.middle_width() - row.middle_width()) < 0.1);
        }
    }
}

TEST_CASE("a straight valley's floor is as wide on cells of 200, 100 and 50 m",
          "[sim][floors]") {
    for (const Along along : {Along::row, Along::diagonal}) {
        CAPTURE(static_cast<int>(along));
        std::array<double, 3> early{};  // after 20 kyr
        std::array<double, 3> late{};   // after 100 kyr
        for (std::size_t k = 0; k < 3; ++k) {
            Valley one = valley(200.0 / (1 << k), along, 2e8, 5e-4);
            one.step(1000.0, 20);
            early[k] = one.middle_width();
            one.step(1000.0, 80);
            late[k] = one.middle_width();
        }
        for (const std::array<double, 3>& width : {early, late}) {
            CHECK(width[0] > 60.0);
            CHECK(std::abs(width[1] - width[0]) < 0.1);
            CHECK(std::abs(width[2] - width[0]) < 0.1);
        }
    }
}

TEST_CASE("the ground that a floor covers is as wide as the floor, within a cell",
          "[sim][floors]") {
    constexpr double dx = 50.0;
    for (const Along along : {Along::row, Along::column, Along::diagonal}) {
        for (const double width : {60.0, 140.0, 220.0, 333.0, 700.0}) {
            CAPTURE(static_cast<int>(along), width);
            Valley one = valley(dx, along, 2e8, 5e-4);
            one.width = lm::Field2D<double>(one.cells, one.cells, dx);
            one.cut = one.width;
            for (std::size_t c = 0; c < one.river.size(); ++c) {
                one.width.values()[c] = one.river[c] != 0 ? width : 0.0;
            }
            lm::RiverCells cells;
            const lm::FloorCells floors = one.cover(cells);
            // The river cells in the middle half of the map, along the river.
            const int half = one.cells / 2;
            int covered = 0;
            for (int j = 0; j < one.cells; ++j) {
                for (int i = 0; i < one.cells; ++i) {
                    const int way = along == Along::row      ? 2 * i
                                    : along == Along::column ? 2 * j
                                                             : i + j;
                    const bool inside = way >= half && way < 3 * half;
                    covered += inside && cells.river[one.h.index(i, j)] != 0 ? 1 : 0;
                }
            }
            const double length =
                half * dx * (along == Along::diagonal ? std::numbers::sqrt2 : 1.0);
            CHECK(std::abs(covered * dx * dx / length - width) <= dx);
            CHECK((floors.covered > 0) == (width > 100.0));
        }
    }
}

TEST_CASE("a cell between two floors is the larger river's", "[sim][floors]") {
    // Two rivers, rows 20 and 22 of 41, with a ridge between them that both floors cover.
    Valley ground = valley(100.0, Along::row, 5e7, 5e-4);
    const auto owner_row = [&](double south_area, double north_area) {
        for (int i = 0; i < 41; ++i) {
            for (const int j : {20, 22}) {
                ground.h(i, j) = 100.0 + 0.1 * i;
            }
            ground.h(i, 21) = 130.0 + 0.1 * i;
        }
        std::vector<lm::Timing> timings;
        ground.water = lm::ground_water(ground.h, all_outlet, 0.0, 1.0, timings);
        lm::Drainage& drainage = ground.water.drainage;
        lm::RiverCells cells{std::vector<std::uint8_t>(ground.h.size(), 0), 0, 0};
        ground.width = lm::Field2D<double>(41, 41, 100.0);
        drainage.area_m2.fill(1e4);
        drainage.upstream_cells.fill(1);
        for (int i = 1; i < 40; ++i) {
            for (const int j : {20, 22}) {
                const std::size_t c = ground.h.index(i, j);
                cells.river[c] = 1;
                ground.width.values()[c] = 220.0;
                drainage.area_m2.values()[c] = j == 20 ? south_area : north_area;
                drainage.upstream_cells.values()[c] = j == 20 ? 20 : 22;
            }
        }
        const lm::FloorCells floors = lm::cover_floors(
            ground.width, ground.water.fill, ground.water.routing, drainage, cells);
        const lm::FloorDrainage owners = lm::owners_drainage(drainage, floors, cells.river);
        const std::size_t between = ground.h.index(20, 21);
        CHECK(cells.river[between] == 1);
        const std::uint32_t owner = floors.owner[between];
        REQUIRE(owner != lm::FloorCells::none);
        CHECK(owners.area_m2.values()[between] == drainage.area_m2.values()[owner]);
        CHECK(owners.upstream_cells.values()[between] == owner / 41);
        // A cell that no floor covers keeps its own.
        CHECK(owners.area_m2.values()[ground.h.index(20, 30)] == 1e4);
        return owner / 41;
    };
    CHECK(owner_row(3e7, 5e7) == 22);
    CHECK(owner_row(5e7, 3e7) == 20);
    CHECK(owner_row(5e7, 5e7) == 20);  // the first of equals
}

TEST_CASE("a cell that the closure gives back is a hillside cell but keeps the floor's width",
          "[sim][floors]") {
    // A river along row 20 whose floor covers the rows beside it. Row 21 is a levee, from which
    // the way down leads north to row 22, which no floor covers; row 19 falls to the river.
    Valley one = valley(100.0, Along::row, 2e8, 5e-4);
    one.width = lm::Field2D<double>(41, 41, 100.0);
    one.cut = one.width;
    for (int i = 0; i < 41; ++i) {
        one.h(i, 21) += 10.0;
        one.h(i, 22) -= 70.0;
        one.width(i, 20) = 250.0;
        one.cut(i, 20) = 5e-4;
    }
    const lm::Drainage made_up = one.water.drainage;
    std::vector<lm::Timing> timings;
    one.water = lm::ground_water(one.h, all_outlet, 0.0, 1.0, timings);
    one.water.drainage = made_up;
    const std::size_t levee = one.h.index(20, 21);
    const std::size_t south = one.h.index(20, 19);
    REQUIRE(one.water.routing.receiver.values()[levee] / 41 == 22);
    REQUIRE(one.water.routing.receiver.values()[south] / 41 == 20);

    lm::RiverCells cells;
    const lm::FloorCells floors = one.cover(cells);
    const lm::FloorDrainage owners =
        lm::owners_drainage(one.water.drainage, floors, cells.river);
    CHECK(cells.river[south] == 1);
    CHECK(cells.river[levee] == 0);
    CHECK(owners.area_m2.values()[south] == 2e8);
    CHECK(owners.area_m2.values()[levee] == 1e4);
    CHECK(floors.owner[levee] != lm::FloorCells::none);
    for (std::size_t c = 0; c < cells.river.size(); ++c) {
        const std::size_t r = one.water.routing.receiver.values()[c];
        if (cells.river[c] != 0) {
            REQUIRE((cells.river[r] != 0 || one.water.fill.holds_level(r)));
        }
    }

    // Under lakes at the step's start: a cell of the floor keeps what it had, and so
    // does one far from it.
    const std::size_t lake = one.h.index(25, 21);
    const std::size_t far = one.h.index(20, 35);
    for (const std::size_t c : {lake, far}) {
        one.water.fill.lake_depth.values()[c] = 1.0;
        one.width.values()[c] = 77.0;
        one.cut.values()[c] = 3e-3;
    }
    const std::size_t dry = one.h.index(20, 34);
    one.width.values()[dry] = 77.0;
    one.step(1000.0);
    CHECK(one.width.values()[floors.owner[levee]] > 0.0);
    CHECK(one.width.values()[levee] == one.width.values()[floors.owner[levee]]);
    CHECK(one.cut.values()[levee] == one.cut.values()[floors.owner[levee]]);
    CHECK(one.width.values()[south] == one.width.values()[floors.owner[south]]);
    for (const std::size_t c : {lake, far}) {
        CHECK(one.width.values()[c] == 77.0);
        CHECK(one.cut.values()[c] == 3e-3);
    }
    CHECK(one.width.values()[dry] == 0.0);
}

TEST_CASE("a river that moves inside its floor keeps its width", "[sim][floors]") {
    Valley stays = valley(100.0, Along::row, 2e8, 1e-4);
    stays.step(1000.0, 200);
    REQUIRE(stays.middle_width() > 200.0);  // so that its floor covers the next row
    Valley moved = valley(100.0, Along::row, 2e8, 1e-4, 1);
    moved.width = stays.width;
    moved.cut = stays.cut;
    Valley fresh = valley(100.0, Along::row, 2e8, 1e-4, 1);
    moved.step(1000.0);
    stays.step(1000.0);
    fresh.step(1000.0);
    CHECK(moved.middle_width() == Approx(stays.middle_width()).epsilon(1e-12));
    CHECK(fresh.middle_width() < 0.5 * moved.middle_width());
}

TEST_CASE("a floor's cut is a mean over ten thousand years", "[sim][floors]") {
    Valley one = valley(100.0, Along::row, 2e8, 5e-4);
    one.step(1000.0, 3);
    CHECK(one.cut.values()[one.middle()] == Approx(5e-4).epsilon(1e-9));
    one.cut_m_per_yr = 5e-3;
    one.step(1000.0);
    const double mean = 5e-4 * std::exp(-0.1) + 5e-3 * (1.0 - std::exp(-0.1));
    CHECK(one.cut.values()[one.middle()] == Approx(mean).epsilon(1e-9));
}

TEST_CASE("whole steps give a valley the same floor on cells of 100 and 50 m", "[sim][floors]") {
    const lm::ErosionConfig erosion =
        with_channels(one_material(1.875e-5, 0.5, 1.0, 1.0), 5e4);
    const lm::Processes processes{erosion, {0.4}, test_delta, no_slides, real_floors};
    std::array<double, 2> width{};
    for (std::size_t k = 0; k < 2; ++k) {
        const double dx = 100.0 / (1 << k);
        World world = straight_valley(dx, 12'000.0, 0.0015, 5e-5);
        world.forcing.rain_m_per_yr = 4.0;  // full rivers, so that the floor covers cells
        lm::CommandQueue none;
        const lm::RunResult result =
            lm::run(world, none, west_outlet, processes, 2000.0 * year, 100);
        CHECK(result.rock_balances());
        CHECK(result.floor_cells > 0);
        std::vector<double> widths;  // of the main river, 1 to 4 km above the outlet
        for (int i = static_cast<int>(1000.0 / dx); i < static_cast<int>(4000.0 / dx); ++i) {
            double widest = 0.0;
            for (int j = 0; j < world.bedrock.ny(); ++j) {
                widest = std::max(widest, world.floor_width_m(i, j));
            }
            widths.push_back(widest);
        }
        width[k] = median(widths);
    }
    CAPTURE(width[0], width[1]);
    CHECK(width[0] > 100.0);
    CHECK(std::abs(width[1] - width[0]) < 0.15 * width[0]);
}

TEST_CASE("a floor narrows in hard rock, leaves its ground, and widens again below",
          "[sim][floors]") {
    // The bed cuts down through a hard layer 60 m thick between soft ones.
    constexpr double dx = 100.0;
    World world = straight_valley(dx, 8000.0, 0.004, 1e-3);
    world.geology.offset_m = lm::Field2D<double>(world.bedrock.nx(), world.bedrock.ny(), dx);
    world.geology.layer_thickness_m = 60.0;
    world.geology.hard_fraction = 0.5;
    world.geology.hard_k_factor = 0.5;
    const std::size_t bed = world.bedrock.index(20, world.bedrock.ny() / 2);
    const auto hard_at = [&](std::int64_t layer) {
        return lm::is_hard_rock(lm::layer_k_factor(world.geology, layer));
    };
    const auto start = static_cast<std::int64_t>(std::floor(world.bedrock.values()[bed] / 60.0));
    while (hard_at(start) || !hard_at(start - 1) || hard_at(start - 2)) {
        ++world.geology.salt;
    }
    const lm::Processes processes{with_channels(one_material(5e-5, 0.5, 1.0, 1.0), 9e5),
                                  no_creep, test_delta, no_slides, {1e-8, 1e-9, 1000.0}};
    std::vector<lm::Timing> timings;
    const auto is_hard = [&] {
        return lm::is_hard_rock(lm::rock_k_factor_at(world.bedrock, world.geology, bed));
    };
    const auto step = [&] {
        const World before = world;
        lm::advance(world, west_outlet, processes, 1000.0 * year, timings);
        return before;
    };
    for (int steps = 0; !is_hard(); ++steps) {
        REQUIRE(steps < 400);
        const World before = step();
        if (is_hard()) {
            const double was = before.floor_width_m.values()[bed];
            CAPTURE(was, world.floor_width_m.values()[bed]);
            CHECK(was > 200.0);  // it covered the cells beside the river
            CHECK(world.floor_width_m.values()[bed] < 200.0);
        }
    }
    const World reached = step();
    for (const int side : {-1, 1}) {  // no floor any more: all that happens there is uplift
        const std::size_t c = world.bedrock.index(20, world.bedrock.ny() / 2 + side);
        CHECK(world.elevation().values()[c] ==
              Approx(reached.elevation().values()[c] + 1.0).epsilon(1e-12));
    }
    const double narrow = world.floor_width_m.values()[bed];
    for (int steps = 0; is_hard(); ++steps) {
        REQUIRE(steps < 400);
        step();
    }
    for (int steps = 0; steps < 40; ++steps) {
        step();
    }
    REQUIRE_FALSE(is_hard());
    CHECK(world.floor_width_m.values()[bed] > 1.5 * narrow);
}

TEST_CASE("the rock ledger closes with valley floors, at two cell sizes", "[sim][floors]") {
    for (const double width_m : {12800.0, 3200.0}) {
        CAPTURE(width_m);
        lm::Config config = layered_config(20.0, 0.5);
        config.map.width_m = width_m;
        World world = lm::generate_world(config);
        const double dx = world.bedrock.dx();
        lm::CommandQueue none;
        const lm::RunResult result = lm::run(world, none, config.boundary,
                                             all_with_floors(5.0 * dx * dx), 700.0 * year, 40);
        CAPTURE(result.rock.residual(), result.rock_limit_m3);
        CHECK(result.rock_balances());
        CHECK(result.rock_limit_m3 < 1e-9 * result.eroded_m3.value());
        CHECK(result.unconverged_cells == 0);
        CHECK(result.floor_cells > 1000);
        CHECK(result.floor_cells < result.river_cells);
        CHECK(result.lake_river_m3.value() > 0.0);
        CHECK(result.handed_creep_m3.value() > 0.0);
        CHECK(result.handed_debris_m3.value() > 0.0);
        for (const lm::Timing& timing : result.timings) {
            CAPTURE(timing.name);
            CHECK(timing.seconds > 0.0);
        }
        for (const double sediment : world.sediment.values()) {
            REQUIRE(sediment >= 0.0);
        }
        for (const double width : world.floor_width_m.values()) {
            REQUIRE((std::isfinite(width) && width >= 0.0));
        }
    }
}

TEST_CASE("with valley floors, a run saved and continued gives the same world as one run",
          "[sim][floors]") {
    const lm::Config config = layered_config(20.0, 0.5);
    const lm::Processes processes = all_with_floors();
    World whole = lm::generate_world(config);
    World first = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, processes, 700.0 * year, 12);
    lm::run(first, none, config.boundary, processes, 700.0 * year, 5);
    CHECK_FALSE(first.floor_width_m.empty());
    World second = save_and_load(first, "floors_split.lmsnap");
    check_same(second, first);
    const lm::RunResult rest =
        lm::run(second, none, config.boundary, processes, 700.0 * year, 7);
    CHECK(rest.floor_cells > 0);
    check_same(second, whole);
}

TEST_CASE("a step with valley floors that is refused changes nothing", "[sim][floors]") {
    // Thick layers: heights that never settle cross thousands of thin ones in every pass.
    const lm::Config config = layered_config(2000.0, 0.5);
    World world = lm::generate_world(config);
    lm::CommandQueue none;
    lm::run(world, none, config.boundary, all_with_floors(), 700.0 * year, 5);
    const World before = world;
    const auto step = [&](const lm::Processes& processes, double years) {
        std::vector<lm::Timing> timings;
        lm::advance(world, config.boundary, processes, years * year, timings);
    };
    lm::Processes harder = all_with_floors(2e5, 10.0);
    harder.erosion.k = 1e-2;
    harder.erosion.k_sediment = 1e-6;  // far harder than the rock: the passes do not settle
    CHECK_THROWS_WITH(step(harder, 100'000.0),
                      Catch::Matchers::ContainsSubstring("did not converge in 100 passes"));
    check_same(world, before);

    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    for (const lm::ValleyFloorConfig bad :
         {lm::ValleyFloorConfig{-1e-9, 1e-9, 300.0}, lm::ValleyFloorConfig{2e-6, 1e-9, 300.0},
          lm::ValleyFloorConfig{nan, 1e-9, 300.0}, lm::ValleyFloorConfig{1e-9, 0.0, 300.0},
          lm::ValleyFloorConfig{0.0, 1e-9, 300.0}, lm::ValleyFloorConfig{1e-9, 1e-9, 0.0},
          lm::ValleyFloorConfig{1e-9, 1e-9, 2e5}, lm::ValleyFloorConfig{1e-9, 1e-9, inf},
          lm::ValleyFloorConfig{1e-9, 1e-9, nan}}) {
        CAPTURE(bad.soft_rate_per_yr, bad.hard_rate_per_yr, bad.belt_depths);
        lm::Processes processes = all_with_floors();
        processes.floors = bad;
        CHECK_THROWS_AS(step(processes, 100.0), std::invalid_argument);
    }
    check_same(world, before);

    // One of the two fields alone.
    world.river_cut_m_per_yr = {};
    CHECK_THROWS_AS(step(all_with_floors(), 100.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::to_snapshot(world, ""), std::invalid_argument);
    world = before;
    CHECK_NOTHROW(step(all_with_floors(), 100.0));
}

TEST_CASE("a snapshot has both fields of the valley floors, or neither", "[sim][floors]") {
    const lm::Config config = layered_config(20.0, 0.5);
    World world = lm::generate_world(config);
    const lm::Snapshot without = lm::to_snapshot(world, "");
    CHECK(without.find(lm::floor_width_name) == nullptr);  // as before S56
    CHECK(lm::world_from_snapshot(without, {}).world.floor_width_m.empty());

    lm::CommandQueue none;
    lm::run(world, none, config.boundary, all_with_floors(), 700.0 * year, 2);
    const lm::Snapshot good = lm::to_snapshot(world, "");
    check_same(lm::world_from_snapshot(good, {}).world, world);
    World other = world;
    other.floor_width_m.values()[7] += 1.0;
    CHECK(lm::world_difference(world, other) == "floors");
    other = world;
    other.river_cut_m_per_yr.values()[7] += 1.0;
    CHECK(lm::world_difference(world, other) == "floors");

    for (const char* name : {lm::floor_width_name, lm::river_cut_name}) {
        CAPTURE(name);
        lm::Snapshot one_alone = good;
        std::erase_if(one_alone.fields, [&](const auto& field) { return field.name == name; });
        CHECK_THROWS_AS(lm::world_from_snapshot(one_alone, {}), std::invalid_argument);
    }
    // One value of one of the two fields changed.
    const auto loads = [&](const char* name, double value) {
        World changed = world;
        (name == lm::floor_width_name ? changed.floor_width_m : changed.river_cut_m_per_yr)
            .values()[3] = value;
        lm::Snapshot snapshot = good;
        std::erase_if(snapshot.fields, [&](const auto& field) { return field.name == name; });
        snapshot.fields.emplace_back(name, name == lm::floor_width_name
                                               ? changed.floor_width_m
                                               : changed.river_cut_m_per_yr);
        lm::world_from_snapshot(snapshot, {});
    };
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    for (const double bad : {-1.0, inf, nan}) {
        CHECK_THROWS_AS(loads(lm::floor_width_name, bad), std::invalid_argument);
    }
    for (const double bad : {inf, nan}) {
        CHECK_THROWS_AS(loads(lm::river_cut_name, bad), std::invalid_argument);
    }
    CHECK_NOTHROW(loads(lm::river_cut_name, -1.0));
}

TEST_CASE("a step with valley floors is the same under the 8 symmetries of the grid",
          "[sim][floors]") {
    // Without a lake, and large enough for rivers of 1 km^2, which get floors to begin with.
    World ground = island(64);
    const lm::Processes processes = all_with_floors(30'000.0);
    std::vector<lm::Timing> timings;
    const lm::GroundWater water =
        lm::ground_water(ground.elevation(), all_outlet, 0.0, 1.0, timings);
    REQUIRE(std::ranges::max(water.fill.lake_depth.values()) == 0.0);
    ground.floor_width_m = lm::Field2D<double>(64, 64, 100.0);
    ground.river_cut_m_per_yr = ground.floor_width_m;
    std::vector<double> areas;
    for (std::size_t c = 0; c < ground.floor_width_m.size(); ++c) {
        const double area = water.drainage.area_m2.values()[c];
        if (area >= lm::floor_least_area_m2) {
            ground.floor_width_m.values()[c] = 0.4 * std::sqrt(area);
            ground.river_cut_m_per_yr.values()[c] = 1e-10 * area;
            areas.push_back(area);
        }
    }
    // No two rivers of the same area, of which the first would own a cell under both.
    std::ranges::sort(areas);
    REQUIRE(std::ranges::adjacent_find(areas) == areas.end());
    World done = ground;
    const lm::StepReport report =
        lm::advance(done, all_outlet, processes, 1000.0 * year, timings);
    REQUIRE(report.floor_cells > 20);
    for (int symmetry = 1; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        World other = turned_world(ground, symmetry);
        lm::advance(other, all_outlet, processes, 1000.0 * year, timings);
        const World expected = turned_world(done, symmetry);
        CHECK(largest_difference(other.bedrock, expected.bedrock) < 1e-9);
        CHECK(largest_difference(other.sediment, expected.sediment) < 1e-9);
        CHECK(largest_difference(other.floor_width_m, expected.floor_width_m) < 1e-9);
        CHECK(largest_difference(other.river_cut_m_per_yr, expected.river_cut_m_per_yr) < 1e-9);
    }
}

TEST_CASE("valley floors do nothing with their rates at 0, or in a step without the load",
          "[sim][floors]") {
    const lm::Config config = layered_config(20.0, 0.5);
    const World start = lm::generate_world(config);
    const auto ran = [&](bool floors, double g, double channel_area_m2) {
        World world = start;
        lm::Processes processes = all_with_floors(channel_area_m2, g);
        if (!floors) {
            processes.floors = {0.0, 0.0, 321.0};
        }
        lm::CommandQueue none;
        const lm::RunResult result =
            lm::run(world, none, config.boundary, processes, 700.0 * year, 10);
        CHECK((result.floor_cells > 0) == !world.floor_width_m.empty());
        return world;
    };
    const World off = ran(false, 1.0, 2e5);
    CHECK(off.floor_width_m.empty());
    check_same(ran(true, 0.0, 2e5), ran(false, 0.0, 2e5));  // g = 0
    check_same(ran(true, 1.0, 0.0), ran(false, 1.0, 0.0));  // no river cells
    const World on = ran(true, 1.0, 2e5);
    CHECK(lm::world_difference(on, off).has_value());

    // A step without floors leaves the widths that a world has, and its ground does not
    // depend on them: with the rates at 0, at g = 0 and without river cells.
    lm::Processes rates_off = all_with_floors();
    rates_off.floors = {};
    for (const lm::Processes& processes :
         {rates_off, all_with_floors(2e5, 0.0), all_with_floors(0.0)}) {
        CAPTURE(processes.floors.on(), processes.erosion.g, processes.erosion.channel_area_m2);
        World stepped = on;
        World bare = on;
        bare.floor_width_m = {};
        bare.river_cut_m_per_yr = {};
        std::vector<lm::Timing> timings;
        lm::advance(stepped, config.boundary, processes, 700.0 * year, timings);
        lm::advance(bare, config.boundary, processes, 700.0 * year, timings);
        CHECK(largest_difference(stepped.floor_width_m, on.floor_width_m) == 0.0);
        CHECK(largest_difference(stepped.river_cut_m_per_yr, on.river_cut_m_per_yr) == 0.0);
        CHECK(largest_difference(stepped.bedrock, bare.bedrock) == 0.0);
        CHECK(largest_difference(stepped.sediment, bare.sediment) == 0.0);
    }
}
