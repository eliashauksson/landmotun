// Lakes fill (S30): the groups and what FILLING does to them, from sim/lakes.hpp, and the
// fans that rivers build into them (S54).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/hash.hpp"

#include "core/field2d.hpp"
#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "sim/channels.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/erosion.hpp"
#include "sim/fan.hpp"
#include "sim/flow.hpp"
#include "sim/lakes.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
using lm::Field2D;
using lm::World;

namespace {

// A world, its fill and routing, and the groups for a step with this rise.
struct Basin {
    World world;
    lm::DepressionFill fill;
    lm::FlowRouting routing;
    lm::LakeGroups groups;

    Basin(const std::vector<double>& profile, const lm::BoundaryConfig& boundary,
          double rise_m = 0.0)
        : Basin(profile_world(profile), boundary, rise_m) {}

    // With the world's own sediment and uplift map.
    Basin(World start, const lm::BoundaryConfig& boundary, double rise_m)
        : world(std::move(start)),
          fill(lm::fill_depressions(world.elevation(), boundary)),
          routing(lm::route_flow(world.elevation(), fill)),
          groups(lm::find_lake_groups(world.elevation(), fill, routing,
                                      lm::CellRise(rise_m, world.uplift_factor, fill))) {}

    std::size_t cell(int i, int j = 1) const {
        return static_cast<std::size_t>(j) * static_cast<std::size_t>(world.bedrock.nx()) +
               static_cast<std::size_t>(i);
    }
    lm::LakeFill fill_up() { return lm::fill_lakes(groups, world.bedrock, world.sediment); }
    double ground(int i, int j = 1) const { return world.bedrock(i, j) + world.sediment(i, j); }
    double capacity_of_middle() const {
        return groups.capacity[static_cast<std::size_t>(groups.slot[cell(2)])];
    }
};

const std::vector<double> basin_profile{0, 130, 100, 100, 140, 180};

// The slopes of the fans in lakes.
constexpr double topset = 0.001;
constexpr double foreset = 0.05;

// Ground with one group of lake cells, and rivers that enter it where a test says.
struct Pond {
    Field2D<double> bedrock;
    Field2D<double> sediment;
    lm::LakeGroups groups;
    lm::FanSpace space;

    explicit Pond(const Field2D<double>& ground,
                  const lm::BoundaryConfig& boundary = west_outlet)
        : bedrock(ground), sediment(ground.nx(), ground.ny(), ground.dx()) {
        const lm::DepressionFill fill = lm::fill_depressions(ground, boundary);
        const lm::FlowRouting routing = lm::route_flow(ground, fill);
        groups = lm::find_lake_groups(ground, fill, routing, lm::CellRise(0.0, {}, fill));
        REQUIRE(groups.exit.size() == 1);
        lm::fill_values(space.marks, ground.size(), std::uint16_t{0});
        lm::make_room_for_fans(groups, space);
    }
    std::size_t cell(int i, int j) const { return bedrock.index(i, j); }
    // What a river brings to a lake cell, m, all of which the lake takes.
    void enter(std::size_t c, double volume) {
        const auto found = std::ranges::lower_bound(groups.cells, c);
        REQUIRE((found != groups.cells.end() && *found == c));
        groups.inflow[static_cast<std::size_t>(found - groups.cells.begin())] = volume;
        groups.river[0] += volume;
    }
    lm::LakeFill fill_up() {
        const lm::LakeFanLaw fans{topset, foreset, space};
        return lm::fill_lakes(groups, bedrock, sediment, &fans);
    }
    double ground(std::size_t c) const { return bedrock.values()[c] + sediment.values()[c]; }
    double gained_m() const {
        lm::CompensatedSum sum;
        for (const double s : sediment.values()) {
            sum.add(s);
        }
        return sum.value();
    }
};

// The room of each list of the fans grown side by side, which no fan may enlarge.
std::vector<std::size_t> lane_rooms(const lm::FanSpace& space) {
    std::vector<std::size_t> rooms;
    for (const lm::FanLists& lane : space.lanes) {
        rooms.insert(rooms.end(), {lane.queued.capacity(), lane.covered.capacity(),
                                   lane.floor.capacity(), lane.deposit.capacity(),
                                   lane.events.capacity()});
    }
    return rooms;
}

constexpr double pond_level = 60.0;

// A square lake of this depth, one cell from the map's edge on every side, that spills
// over the middle of the west edge.
Field2D<double> square_pond(int cells, double dx, double depth_m) {
    Field2D<double> ground(cells, cells, dx);
    ground.fill(pond_level + 20.0);
    for (int j = 1; j + 1 < cells; ++j) {
        for (int i = 1; i + 1 < cells; ++i) {
            ground(i, j) = pond_level - depth_m;
        }
    }
    ground(0, cells / 2) = pond_level;
    return ground;
}

// The P(R, d) of SHAPE in sim/fan.hpp, on a lake.
double cone(double radius_m, double d) {
    return pond_level + (radius_m >= d ? topset : foreset) * (radius_m - d);
}

double distance_m(const Pond& pond, std::size_t a, std::size_t b) {
    const std::size_t width = static_cast<std::size_t>(pond.bedrock.nx());
    const double di = static_cast<double>(a % width) - static_cast<double>(b % width);
    const double dj = static_cast<double>(a / width) - static_cast<double>(b / width);
    return pond.bedrock.dx() * std::hypot(di, dj);
}

// The R of a fan that covers its own inlet to above the water.
double radius_at(const Pond& pond, std::size_t inlet) {
    return (pond.ground(inlet) - pond_level) / topset;
}

// The volume, m over one cell, of a cone of this radius on a bed depth_m under water.
double cone_volume(double radius_m, double depth_m, double dx) {
    const int reach = static_cast<int>((radius_m + depth_m / foreset) / dx) + 1;
    lm::CompensatedSum volume;
    for (int j = -reach; j <= reach; ++j) {
        for (int i = -reach; i <= reach; ++i) {
            const double p = cone(radius_m, dx * std::hypot(i, j));
            volume.add(std::max(0.0, p - (pond_level - depth_m)));
        }
    }
    return volume.value();
}

}  // namespace

TEST_CASE("the lake cells with one exit are one group, with the room of their depth",
          "[sim][lakes]") {
    Basin b(basin_profile, west_outlet);
    REQUIRE_FALSE(b.groups.empty());
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    CHECK(b.groups.slot[b.cell(3)] == b.groups.slot[b.cell(2)]);
    CHECK(b.groups.exit[g] == b.cell(1));
    CHECK(b.groups.is_exit(b.cell(1)));
    CHECK(b.fill.base_level.values()[b.groups.exit[g]] == 0);
    CHECK(b.groups.capacity[g] == 60.0);  // 30 m in each of the two cells of the row
    CHECK_FALSE(b.groups.is_lake(b.cell(4)));
}

TEST_CASE("a ground without lakes has no groups", "[sim][lakes]") {
    Basin b({0, 10, 20, 30}, west_outlet);
    CHECK(b.groups.empty());
    World world = b.world;
    const lm::LakeFill result = lm::fill_lakes(b.groups, world.bedrock, world.sediment);
    CHECK(result.river_m3 == 0.0);
    CHECK(result.full_groups == 0);
}

TEST_CASE("a lake takes the same fraction of the room of each cell", "[sim][lakes]") {
    Basin b(basin_profile, west_outlet);
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    b.groups.river[g] = 0.25 * b.groups.capacity[g];
    const lm::LakeFill result = b.fill_up();
    CHECK(b.world.sediment(2, 1) == Approx(7.5).epsilon(1e-14));
    CHECK(b.world.sediment(3, 1) == Approx(7.5).epsilon(1e-14));
    CHECK(result.full_groups == 0);
    CHECK(result.excess_m3 == 0.0);
    CHECK(result.river_m3 == Approx(15.0 * 100.0 * 100.0).epsilon(1e-14));
}

TEST_CASE("a lake that fills reaches its spill level and no higher", "[sim][lakes]") {
    Basin b(basin_profile, west_outlet);
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    b.groups.river[g] = b.groups.capacity[g];
    const lm::LakeFill result = b.fill_up();
    CHECK(result.full_groups == 1);
    for (const int i : {2, 3}) {
        CHECK(b.ground(i) >= 130.0);  // not below the water, bit for bit
        CHECK(b.ground(i) <= 130.0 * (1.0 + 1e-14));
    }
    // With the spill unchanged, the next fill finds no lake there.
    const lm::DepressionFill next = lm::fill_depressions(b.world.elevation(), west_outlet);
    CHECK(next.lake_depth(2, 1) == 0.0);
    CHECK(next.lake_depth(3, 1) == 0.0);
}

TEST_CASE("creep that does not fit leaves, and what fits stays", "[sim][lakes]") {
    Basin b(basin_profile, west_outlet);
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    b.groups.river[g] = 20.0;
    b.groups.creep[g].add(100.0);  // the room left is 40 m
    const lm::LakeFill result = b.fill_up();
    const double dx2 = 100.0 * 100.0;
    CHECK(result.full_groups == 1);
    CHECK(result.creep_m3 == Approx(40.0 * dx2).epsilon(1e-14));
    CHECK(result.excess_m3 == Approx(60.0 * dx2).epsilon(1e-14));
    CHECK(b.ground(2) >= 130.0);
}

TEST_CASE("creep that fits raises the lake in proportion", "[sim][lakes]") {
    Basin b(basin_profile, west_outlet);
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    b.groups.river[g] = 12.0;
    b.groups.creep[g].add(18.0);  // 30 of 60 m
    const lm::LakeFill result = b.fill_up();
    CHECK(result.full_groups == 0);
    CHECK(result.excess_m3 == 0.0);
    CHECK(b.world.sediment(2, 1) == Approx(15.0).epsilon(1e-14));
    CHECK(b.world.sediment(3, 1) == Approx(15.0).epsilon(1e-14));
}

TEST_CASE("a lake spilling to an outlet cell keeps its level while its bed rises",
          "[sim][lakes]") {
    const double rise = 5.0;
    Basin b({100, 90, 90, 150, 200}, west_outlet, rise);
    REQUIRE_FALSE(b.groups.empty());
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(1)]);
    CHECK(b.fill.base_level.values()[b.groups.exit[g]] == 1);
    CHECK(b.groups.exit[g] == b.cell(0));
    CHECK(b.groups.capacity[g] == Approx(2.0 * 5.0).epsilon(1e-14));  // 100 - (90 + 5)
}

TEST_CASE("a lake sinks with the outlet cell it spills to", "[sim][lakes]") {
    World world = profile_world({100, 90, 90, 150, 200});
    world.uplift_factor = Field2D<double>(5, 3, 100.0);
    for (int j = 0; j < 3; ++j) {
        world.uplift_factor(0, j) = -0.4;
        world.uplift_factor(1, j) = -0.2;
        world.uplift_factor(2, j) = -0.2;
    }
    const auto lake = [&](double rise_m) {
        Basin b(world, west_outlet, rise_m);
        REQUIRE(b.groups.exit.size() == 3);  // one a row
        const auto g = static_cast<std::size_t>(b.groups.slot[b.cell(1)]);
        CHECK(b.groups.exit[g] == b.cell(0));
        CHECK(b.fill.base_level.values()[b.cell(0)] == 1);
        double level = 0.0;
        double least_room = 1e9;
        for (std::size_t k = 0; k < b.groups.cells.size(); ++k) {
            if (b.groups.cells[k] == b.cell(1) || b.groups.cells[k] == b.cell(2)) {
                level = b.groups.top[k];
                least_room = std::min(least_room, b.groups.room[k]);
            }
        }
        return std::array{level, least_room, b.groups.capacity[g]};
    };
    // The exit sinks by 2 m to 98 and the beds by 1 m to 89.
    const auto slow = lake(5.0);
    CHECK(slow[0] == Approx(98.0).epsilon(1e-14));
    CHECK(slow[1] == Approx(9.0).epsilon(1e-13));
    CHECK(slow[2] == Approx(18.0).epsilon(1e-13));
    // By 20 m to 80 and by 10 m to 80: the beds come up to the water.
    const auto fast = lake(50.0);
    CHECK(fast[0] == Approx(80.0).epsilon(1e-14));
    CHECK(fast[1] == 0.0);
    CHECK(fast[2] == 0.0);
}

TEST_CASE("a lake that sinks with its outlet cell is not left a rounding deep", "[sim][lakes]") {
    // Shallow pools that spill onto an outlet cell with sediment. As in a step, the groups
    // are made first, then the bedrock moves by RISE and the lake gets all it has room for.
    // The exit's ground is then (b + rise) + s, and the level that ROOM gave (b + s) + rise.
    lm::Xoshiro256ss random(8);
    const auto between = [&](double low, double high) {
        return low + (high - low) * random.uniform01();
    };
    int below = 0;
    int needed = 0;
    for (int n = 0; n < 2000; ++n) {
        const double level = between(6.0, 7.0);
        World world = profile_world({level, level - 0.002, level - 0.002, 150, 200});
        const double cover = between(0.5, 3.0);
        for (int j = 0; j < 3; ++j) {
            world.sediment(0, j) = cover;
            world.bedrock(0, j) = level - cover;
        }
        world.uplift_factor = Field2D<double>(5, 3, 100.0);
        world.uplift_factor.fill(-1.0);
        const double rise_m = between(0.3, 0.4);
        Basin b(world, west_outlet, rise_m);
        REQUIRE(b.groups.exit.size() == 3);
        const double ground_before = b.ground(0);
        const lm::CellRise rise(rise_m, b.world.uplift_factor, b.fill);
        for (std::size_t c = 0; c < b.world.bedrock.size(); ++c) {
            b.world.bedrock.values()[c] += rise(c);
        }
        for (std::size_t g = 0; g < b.groups.exit.size(); ++g) {
            b.groups.river[g] = b.groups.capacity[g];
        }
        CHECK(b.fill_up().full_groups == 3);
        below += b.ground(1) < b.ground(0) || b.ground(2) < b.ground(0) ? 1 : 0;
        needed += b.ground(0) > ground_before + rise(b.cell(0)) ? 1 : 0;
    }
    CHECK(below == 0);
    CHECK(needed >= 50);  // the level alone would be too low there
}

TEST_CASE("a lake whose exit rises keeps its depth as room", "[sim][lakes]") {
    Basin b({0, 130, 128, 100, 140, 180}, west_outlet, 5.0);
    REQUIRE_FALSE(b.groups.empty());
    // The water surface rises with the exit, to 135 m, as the bed does: the room
    // of a cell is its depth, 2 m and 30 m, also for the cell shallower than the rise.
    CHECK(b.capacity_of_middle() == Approx(32.0).epsilon(1e-14));
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    b.groups.river[g] = b.groups.capacity[g];
    for (const int i : {2, 3}) {
        b.world.bedrock(i, 1) += 5.0;  // uplift comes before FILLING
    }
    b.fill_up();
    CHECK(b.ground(2) >= 135.0);
    CHECK(b.world.sediment(2, 1) == Approx(2.0).epsilon(1e-14));
    CHECK(b.world.sediment(3, 1) == Approx(30.0).epsilon(1e-14));
}

TEST_CASE("the rock ledger closes with lakes filling, at two cell sizes, with and without deposition",
          "[sim][lakes]") {
    for (const double width_m : {12800.0, 3200.0}) {
        for (const double g : {0.0, 1.0}) {
            CAPTURE(width_m, g);
            lm::Config config = terrain_config();
            config.map.width_m = width_m;
            World world = lm::generate_world(config);
            lm::CommandQueue none;
            const lm::RunResult result = lm::run(
                    world, none, config.boundary,
                    {one_material(1e-4, 0.5, 1.0, g), {0.5}, test_delta, no_slides}, 700.0 * year,
                    20);
            CAPTURE(result.rock.residual(), result.rock_limit_m3);
            CHECK(result.rock_balances());
            CHECK(result.lake_river_m3.value() > 0.0);
            CHECK(result.lake_creep_m3.value() > 0.0);
            CHECK(result.full_lakes > 0);
            // Nothing was lost to rounding of the layers.
            double least = 0.0;
            for (const double thickness : world.sediment.values()) {
                least = std::min(least, thickness);
            }
            CHECK(least >= 0.0);
        }
    }
}

TEST_CASE("a run in two parts gives the world of one run, with lakes", "[sim][lakes]") {
    const lm::Config config = terrain_config();
    const lm::ErosionConfig erosion = one_material(1e-4, 0.5, 1.0, 1.0);
    World whole = lm::generate_world(config);
    World parts = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, {erosion, {0.5}, test_delta, no_slides}, 700.0 * year,
            10);
    lm::run(parts, none, config.boundary, {erosion, {0.5}, test_delta, no_slides}, 700.0 * year, 4);
    lm::run(parts, none, config.boundary, {erosion, {0.5}, test_delta, no_slides}, 700.0 * year, 6);
    CHECK(lm::hash_field(whole.bedrock) == lm::hash_field(parts.bedrock));
    CHECK(lm::hash_field(whole.sediment) == lm::hash_field(parts.sediment));
}

TEST_CASE("creep fills a lake and the lake never ends above its spill", "[sim][lakes]") {
    // Creep alone on a basin with a spill. The spill itself creeps down to the
    // outlet, so the lake follows it down; the cells never pass the first spill.
    World world = profile_world(basin_profile);
    lm::CommandQueue none;
    const lm::RunResult first =
        lm::run(world, none, west_outlet, {no_erosion, {0.5}, test_delta, no_slides}, 1000.0 * year,
                1);
    CHECK(first.lake_creep_m3.value() > 0.0);
    CHECK(world.sediment(2, 1) > 0.0);
    for (int step = 0; step < 30; ++step) {
        const lm::RunResult result =
            lm::run(world, none, west_outlet, {no_erosion, {0.5}, test_delta, no_slides},
                    1000.0 * year, 1);
        CHECK(result.rock_balances());
        for (const int i : {2, 3}) {
            CHECK(world.elevation()(i, 1) <= 130.0);
        }
    }
}

TEST_CASE("under uplift no lake stays a rounding deep", "[sim][lakes]") {
    // Uplift adds to the bedrock before the water level is added to: a full lake
    // must still not stand a rounding below its exit at the next fill, or the cell
    // would be a lake cell, which never erodes, for ever. (A lake that a partial
    // fill, or a fan, leaves a rounding short is full at the next step.)
    const lm::Config config = terrain_config();
    const World start = lm::generate_world(config);
    for (const bool fans : {false, true}) {
        CAPTURE(fans);
        lm::Processes processes{one_material(1e-4, 0.5, 1.0, 1.0), {0.5}, test_delta, no_slides};
        if (fans) {
            processes.erosion.channel_area_m2 = 2e5;
            processes.delta.lake_topset_slope = topset;
        }
        World world = start;
        lm::CommandQueue none;
        std::vector<char> was_shallow(world.bedrock.size(), 0);
        int stayed = 0;
        double river_m3 = 0.0;
        for (int step = 0; step < 40; ++step) {
            river_m3 += lm::run(world, none, config.boundary, processes, 700.0 * year, 1)
                            .lake_river_m3.value();
            const lm::DepressionFill fill =
                lm::fill_depressions(world.elevation(), config.boundary);
            const auto depth = fill.lake_depth.values();
            for (std::size_t c = 0; c < depth.size(); ++c) {
                const bool shallow = depth[c] > 0.0 && depth[c] < 1e-9;
                stayed += (shallow && was_shallow[c] != 0) ? 1 : 0;
                was_shallow[c] = shallow ? 1 : 0;
            }
        }
        CHECK(stayed == 0);
        CHECK(river_m3 > 0.0);
    }
}

TEST_CASE("a river builds a sloping fan into a lake", "[sim][lakes]") {
    constexpr int cells = 41;
    constexpr double depth = 10.0;
    World empty = flat_world(cells, cells, 0.0);
    empty.bedrock = square_pond(cells, 100.0, depth);
    const auto filled = [&](int symmetry) {
        // Every edge an outlet, since the exit can be on any of them.
        Pond pond(turned_world(empty, symmetry).bedrock, all_outlet);
        const std::size_t inlet = turned(22, 17, cells, symmetry);
        pond.enter(inlet, cone_volume(1000.0, depth, 100.0) + 7.0);
        pond.fill_up();
        return std::pair(pond, inlet);
    };
    const auto [pond, inlet] = filled(0);
    const double radius = radius_at(pond, inlet);
    CHECK(radius > 1000.0);
    CHECK(radius < 1050.0);
    int off = 0;
    int land = 0;
    for (const std::uint32_t c : pond.groups.cells) {
        const double expected = std::max(pond.bedrock.values()[c],
                                         cone(radius, distance_m(pond, c, inlet)));
        off += std::abs(pond.ground(c) - expected) > 1e-9 ? 1 : 0;  // covered partly
        land += pond.ground(c) > pond_level ? 1 : 0;
    }
    CHECK(off <= 1);
    CHECK(land > 250);  // above the water, which a level fill never is
    World done = empty;
    done.sediment = pond.sediment;
    for (int symmetry = 1; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        CHECK(largest_difference(turned_world(done, symmetry).sediment,
                                 filled(symmetry).first.sediment) < 1e-9);
    }
}

TEST_CASE("two equal rivers facing each other meet halfway", "[sim][lakes]") {
    constexpr double depth = 10.0;
    Pond pond(square_pond(41, 100.0, depth));
    const std::size_t west = pond.cell(12, 20);
    const std::size_t east = pond.cell(28, 20);
    const double volume = cone_volume(850.0, depth, 100.0);  // 1600 m apart
    pond.enter(west, volume);
    pond.enter(east, volume);
    pond.fill_up();
    const double r_west = radius_at(pond, west);
    const double r_east = radius_at(pond, east);
    int off = 0;
    for (const std::uint32_t c : pond.groups.cells) {
        const double expected = std::max({pond.bedrock.values()[c],
                                          cone(r_west, distance_m(pond, c, west)),
                                          cone(r_east, distance_m(pond, c, east))});
        off += std::abs(pond.ground(c) - expected) > 1e-9 ? 1 : 0;
    }
    CHECK(off <= 2);  // one of each fan covered partly
    int rows = 0;
    for (int j = 15; j <= 25; ++j) {
        int lowest = 12;
        for (int i = 12; i <= 28; ++i) {
            lowest = pond.ground(pond.cell(i, j)) < pond.ground(pond.cell(lowest, j)) ? i : lowest;
        }
        CAPTURE(j, lowest);
        CHECK(std::abs(lowest - 20) <= 1);
        // That it lies above the bed: the fans meet there.
        rows += pond.ground(pond.cell(lowest, j)) > pond_level - depth ? 1 : 0;
    }
    CHECK(rows == 11);
}

TEST_CASE("fans and the level fill hold what the lake took, at two cell sizes", "[sim][lakes]") {
    for (const double dx : {100.0, 50.0}) {
        CAPTURE(dx);
        Pond pond(square_pond(41, dx, 10.0));
        pond.enter(pond.cell(5, 9), 1234.5);
        pond.enter(pond.cell(30, 33), 345.75);
        pond.enter(pond.cell(30, 34), 34.25);
        pond.groups.creep[0].add(77.125);
        const double took = 1234.5 + 345.75 + 34.25 + 77.125;
        const lm::LakeFill result = pond.fill_up();
        const double dx2 = dx * dx;
        CHECK(std::abs(pond.gained_m() - took) * dx2 <= result.rounding_m3);
        CHECK(result.rounding_m3 < 1e-9 * took * dx2);
        CHECK(result.river_m3 == Approx((took - 77.125) * dx2).epsilon(1e-14));
        CHECK(result.creep_m3 == Approx(77.125 * dx2).epsilon(1e-14));
        CHECK(result.excess_m3 == 0.0);
        CHECK(result.full_groups == 0);
        int changed_outside = 0;
        for (std::size_t c = 0; c < pond.sediment.size(); ++c) {
            changed_outside +=
                !pond.groups.is_lake(c) && pond.sediment.values()[c] != 0.0 ? 1 : 0;
        }
        CHECK(changed_outside == 0);
    }
}

TEST_CASE("what a pool has no room for fills the other pool of its exit", "[sim][lakes]") {
    // Two pools that touch the exit, (0, 10), and not each other: two cells 2 m deep, and
    // 72 cells 5 m deep.
    Field2D<double> ground(14, 20, 100.0);
    ground.fill(pond_level + 20.0);
    ground(0, 10) = pond_level;
    ground(1, 11) = ground(2, 12) = pond_level - 2.0;
    for (int j = 2; j <= 9; ++j) {
        for (int i = 1; i <= 9; ++i) {
            ground(i, j) = pond_level - 5.0;
        }
    }
    Pond pond(ground);
    REQUIRE(pond.groups.cells.size() == 74);
    pond.enter(pond.cell(2, 12), 50.0);
    const lm::LakeFill result = pond.fill_up();
    // SHUT IN: the fan ends as its last cell is all topset, at R = one diagonal.
    const double radius = 100.0 * std::sqrt(2.0);
    CHECK(pond.ground(pond.cell(2, 12)) == Approx(pond_level + topset * radius).epsilon(1e-14));
    CHECK(pond.ground(pond.cell(1, 11)) == Approx(pond_level).epsilon(1e-14));
    const double rest = 50.0 - (4.0 + topset * radius);
    int off = 0;
    for (int j = 2; j <= 9; ++j) {
        for (int i = 1; i <= 9; ++i) {
            off += std::abs(pond.sediment(i, j) - rest / 72.0) > 1e-12 ? 1 : 0;
        }
    }
    CHECK(off == 0);
    CHECK(result.excess_m3 == 0.0);
    CHECK(std::abs(pond.gained_m() - 50.0) * 1e4 <= result.rounding_m3);
}

TEST_CASE("after fans, creep fills what is still under water level", "[sim][lakes]") {
    const Pond empty(square_pond(41, 100.0, 10.0));
    const auto filled = [&](double creep) {
        Pond pond = empty;
        pond.enter(pond.cell(20, 20), cone_volume(1000.0, 10.0, 100.0));
        pond.groups.creep[0].add(creep);
        const lm::LakeFill result = pond.fill_up();
        CHECK(result.excess_m3 == 0.0);
        return pond;
    };
    const Pond fans = filled(0.0);
    lm::CompensatedSum open;
    for (const std::uint32_t c : fans.groups.cells) {
        open.add(std::max(0.0, pond_level - fans.ground(c)));
    }
    const Pond both = filled(0.25 * open.value());
    int dry = 0;
    int off = 0;
    for (const std::uint32_t c : fans.groups.cells) {
        const double room = pond_level - fans.ground(c);
        const double rose = both.ground(c) - fans.ground(c);
        if (room <= 0.0) {
            ++dry;
            off += rose != 0.0 ? 1 : 0;
        } else {
            off += std::abs(rose - 0.25 * room) > 1e-10 ? 1 : 0;
        }
    }
    CHECK(off == 0);
    CHECK(dry > 250);
}

TEST_CASE("a lake that takes all it has room for ends full, or its last water waits",
          "[sim][lakes]") {
    // All the room as creep: the lake is full, as without fans.
    Pond level(square_pond(41, 100.0, 10.0));
    level.groups.creep[0].add(2.0 * level.groups.capacity[0]);
    const lm::LakeFill filled = level.fill_up();
    CHECK(filled.full_groups == 1);
    CHECK(filled.excess_m3 == Approx(level.groups.capacity[0] * 1e4).epsilon(1e-14));
    for (const std::uint32_t c : level.groups.cells) {
        REQUIRE(level.ground(c) >= pond_level);
    }
    // All of it from a river: part stands above the water, so water is left elsewhere.
    Pond fan(square_pond(41, 100.0, 10.0));
    fan.enter(fan.cell(20, 20), fan.groups.capacity[0]);
    const lm::LakeFill result = fan.fill_up();
    CHECK(result.full_groups == 0);
    CHECK(result.excess_m3 == 0.0);
    CHECK(fan.ground(fan.cell(20, 20)) > pond_level + 1.0);
    CHECK(fan.ground(fan.cell(1, 1)) < pond_level);
    CHECK(std::abs(fan.gained_m() - fan.groups.capacity[0]) * 1e4 <= result.rounding_m3);
}

TEST_CASE("INFLOW adds up to what each lake took while it has room", "[sim][lakes]") {
    const World world = lm::generate_world(terrain_config());
    const Field2D<double> start = world.elevation();
    const double dx = start.dx();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(start, west_closed, 0.0, 1.0, timings);
    const std::vector<std::uint8_t> river =
        lm::find_river_cells(water.fill, water.drainage.area_m2, 5.0 * dx * dx).river;
    std::vector<double> handed(start.size(), 0.0);
    for (std::size_t c = 0; c < river.size(); ++c) {
        handed[c] = river[c] != 0 ? 0.01 : 0.0;
    }
    lm::LakeGroups lakes = lm::find_lake_groups(start, water.fill, water.routing,
                                                lm::CellRise(0.0, {}, water.fill));
    const lm::ErosionLaw law{.k_dt = 1e-3, .m = 0.5, .g = 1.0, .k_dt_sediment = 1e-3,
                             .g_sediment = 1.0, .handed = handed};
    lm::RawVector<double> q_in;
    const auto erode = [&] {
        Field2D<double> surface = start;
        lm::erode_and_deposit(surface, start, world.sediment, water.fill, water.routing,
                              water.drainage.area_m2, water.drainage.upstream_cells, law, q_in,
                              lakes, river);
    };
    erode();
    CHECK(lakes.inflow.empty());  // not asked for
    lakes.inflow.assign(3, 0.0);
    CHECK_THROWS_AS(erode(), std::invalid_argument);
    lakes.inflow.assign(lakes.cells.size(), -1.0);
    erode();
    std::vector<lm::CompensatedSum> entered(lakes.exit.size());
    for (std::size_t k = 0; k < lakes.cells.size(); ++k) {
        entered[static_cast<std::size_t>(lakes.slot[lakes.cells[k]])].add(lakes.inflow[k]);
    }
    int with_room = 0;
    int without = 0;
    for (std::size_t g = 0; g < entered.size(); ++g) {
        CAPTURE(g);
        if (lakes.river[g] < lakes.capacity[g]) {
            CHECK(entered[g].value() == Approx(lakes.river[g]).epsilon(1e-12));
            with_room += lakes.river[g] > 0.0 ? 1 : 0;
        } else {
            CHECK(entered[g].value() >= lakes.river[g] * (1.0 - 1e-12));
            ++without;
        }
    }
    CHECK(with_room > 3);
    CHECK(without > 0);
}

TEST_CASE("a lake that spills into another lake brings it its rest", "[sim][lakes]") {
    // In each row a lake at cell 4 that spills over cell 3 into the lake at cell 2, which
    // spills over cell 1. The rivers of cell 6 bring 100 m, and nothing erodes.
    const World world = profile_world({0, 1200, 1000, 1300, 1280, 1400, 1500});
    const Field2D<double> start = world.elevation();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(start, west_outlet, 0.0, 1.0, timings);
    lm::LakeGroups lakes = lm::find_lake_groups(start, water.fill, water.routing,
                                                lm::CellRise(0.0, {}, water.fill));
    REQUIRE(lakes.cells.size() == 6);
    lakes.inflow.assign(lakes.cells.size(), 0.0);
    std::vector<std::uint8_t> river(start.size(), 1);
    std::vector<double> handed(start.size(), 0.0);
    for (const std::size_t c : {6u, 13u, 20u}) {
        handed[c] = 100.0;
    }
    Field2D<double> surface = start;
    lm::RawVector<double> q_in;
    lm::erode_and_deposit(surface, start, world.sediment, water.fill, water.routing,
                          water.drainage.area_m2, water.drainage.upstream_cells,
                          {.k_dt = 0.0, .m = 0.5, .k_dt_sediment = 0.0, .g_sediment = 0.0,
                           .handed = handed},
                          q_in, lakes, river);
    double lower = 0.0;
    double upper = 0.0;
    for (std::size_t k = 0; k < lakes.cells.size(); ++k) {
        (lakes.cells[k] % 7 == 2 ? lower : upper) += lakes.inflow[k];
    }
    CHECK(upper == 300.0);
    CHECK(lower == 300.0 - 3.0 * 20.0);  // the upper lakes keep their 20 m each
}

TEST_CASE("lakes get their groups in the stack's order, however it is cut", "[sim][lakes]") {
    // Rough ground full of pits, at all heights, that drains to every edge.
    constexpr int cells = 160;
    Field2D<double> ground(cells, cells, 100.0);
    for (std::size_t c = 0; c < ground.size(); ++c) {
        ground.values()[c] = 50.0 * lm::u64_to_unit_double(lm::splitmix64_mix(c + 1));
    }
    const lm::DepressionFill fill = lm::fill_depressions(ground, all_outlet, -1.0);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    REQUIRE(routing.pieces() > 1);
    const lm::LakeGroups groups =
        lm::find_lake_groups(ground, fill, routing, lm::CellRise(0.0, {}, fill));

    // The definition: a cell's group is that of the first cell down its way that is no lake
    // cell, and the groups are in the order in which the stack first meets one of their cells.
    const auto depth = fill.lake_depth.values();
    const auto exit_of = [&](std::uint32_t c) {
        while (depth[c] > 0.0) {
            c = routing.receiver.values()[c];
        }
        return c;
    };
    std::vector<std::uint32_t> exits;
    std::vector<std::uint32_t> first_at;
    std::vector<std::int32_t> slot(ground.size(), lm::LakeGroups::none);
    std::vector<int> ways_in(ground.size(), 0);  // lake cells that drain straight to an exit
    for (std::size_t at = 0; at < routing.stack.size(); ++at) {
        const std::uint32_t c = routing.stack[at];
        if (!(depth[c] > 0.0)) {
            continue;
        }
        const std::uint32_t exit = exit_of(c);
        ways_in[exit] += routing.receiver.values()[c] == exit ? 1 : 0;
        if (slot[exit] == lm::LakeGroups::none) {
            slot[exit] = -2 - static_cast<std::int32_t>(exits.size());
            exits.push_back(exit);
            first_at.push_back(static_cast<std::uint32_t>(at));
        }
        slot[c] = -2 - slot[exit];
    }
    REQUIRE(exits.size() > 500);
    REQUIRE(std::ranges::any_of(ways_in, [](int ways) { return ways > 1; }));
    CHECK(groups.exit == exits);
    CHECK(groups.first_at == first_at);
    CHECK(std::ranges::equal(groups.slot, slot));
}

TEST_CASE("the fans of many lakes are those of each lake alone", "[sim][lakes]") {
    // Lakes of 3 x 3 to 8 x 8 cells in a grid, each with several rivers; neighbours share a
    // wall one cell thick.
    constexpr int cells = 181;
    Field2D<double> ground(cells, cells, 100.0);
    const auto random = [](std::size_t c, std::uint64_t salt) {
        return lm::u64_to_unit_double(lm::splitmix64_mix(c + salt));
    };
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            const std::size_t lake = ground.index(i / 9, j / 9);
            const int size = 3 + static_cast<int>(6.0 * random(lake, 7));
            const bool water = i % 9 > 0 && i % 9 <= size && j % 9 > 0 && j % 9 <= size;
            ground(i, j) = water ? 100.0 - 20.0 * random(ground.index(i, j), 8) : 120.0 + i;
        }
    }
    const lm::DepressionFill fill = lm::fill_depressions(ground, all_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    lm::LakeGroups start =
        lm::find_lake_groups(ground, fill, routing, lm::CellRise(0.0, {}, fill));
    REQUIRE(start.exit.size() > 300);
    lm::FanSpace space;
    lm::fill_values(space.marks, ground.size(), std::uint16_t{0});
    lm::make_room_for_fans(start, space);
    for (std::size_t k = 0; k < start.cells.size(); ++k) {
        const auto g = static_cast<std::size_t>(start.slot[start.cells[k]]);
        if (random(k, 9) < 0.2) {
            start.inflow[k] = 0.05 * start.capacity[g] * random(k, 10);
            start.river[g] += start.inflow[k];
        }
    }
    const lm::LakeFanLaw law{topset, foreset, space};
    const Field2D<double> none(cells, cells, 100.0);

    Field2D<double> expected = none;
    double kept_m3 = 0.0;
    for (std::size_t g = 0; g < start.exit.size(); ++g) {
        lm::LakeGroups one = start;
        for (std::size_t other = 0; other < one.river.size(); ++other) {
            one.river[other] = other == g ? start.river[g] : 0.0;
        }
        kept_m3 += lm::fill_lakes(one, ground, expected, &law).river_m3;
    }
    for (const unsigned threads : {1u, 4u}) {
        CAPTURE(threads);
        lm::set_thread_count(threads);
        lm::LakeGroups all = start;
        Field2D<double> sediment = none;
        const lm::LakeFill result = lm::fill_lakes(all, ground, sediment, &law);
        lm::set_thread_count(0);
        CHECK(std::ranges::equal(sediment.values(), expected.values()));
        CHECK(std::abs(result.river_m3 - kept_m3) <= 1e-9 * kept_m3);
        CHECK(std::ranges::all_of(space.marks, [](std::uint16_t mark) { return mark == 0; }));
    }
}

TEST_CASE("a fan in a lake that needs more room than the others share is built too",
          "[sim][lakes]") {
    // Of the 88804 cells, 30 m deep, the fan covers most.
    constexpr int cells = 300;
    Pond pond(square_pond(cells, 100.0, 30.0));
    const std::size_t large = pond.cell(150, 150);
    const std::size_t small = pond.cell(20, 20);
    pond.enter(large, 2'500'000.0);
    pond.enter(small, 200.0);
    const double brought = 2'500'200.0;

    Field2D<double> expected = pond.sediment;
    const lm::DeltaConfig shape{topset, foreset, 0.0, 1.0};
    lm::FanTotals totals;
    lm::FanSpace space;
    lm::fill_values(space.marks, expected.size(), std::uint16_t{0});
    space.fit(expected.size());
    lm::Fan fan(pond.groups.slot, 0, pond_level, shape, pond.bedrock, expected, space);
    REQUIRE(fan.place(static_cast<std::uint32_t>(large), 2'500'000.0, totals));
    REQUIRE(std::ranges::count_if(expected.values(), [](double s) { return s > 0.0; }) >
            static_cast<std::ptrdiff_t>(lm::FanSpace::lane_cells));
    REQUIRE(fan.place(static_cast<std::uint32_t>(small), 200.0, totals));

    const std::vector<std::size_t> rooms = lane_rooms(pond.space);
    pond.fill_up();
    CHECK(lane_rooms(pond.space) == rooms);  // nothing is allocated during the stage
    double largest_gap = 0.0;
    for (std::size_t c = 0; c < expected.size(); ++c) {
        largest_gap = std::max(largest_gap,
                               std::abs(pond.sediment.values()[c] - expected.values()[c]));
    }
    CHECK(largest_gap <= 1e-9);
    CHECK(std::abs(pond.gained_m() - brought) <= 1e-5);
}

TEST_CASE("fans in lakes need an inflow and their working space", "[sim][lakes]") {
    Pond pond(square_pond(11, 100.0, 10.0));
    pond.enter(pond.cell(5, 5), 20.0);
    Pond no_inflow = pond;
    no_inflow.groups.inflow.clear();
    CHECK_THROWS_AS(no_inflow.fill_up(), std::invalid_argument);
    Pond no_space = pond;
    no_space.space.marks.clear();
    CHECK_THROWS_AS(no_space.fill_up(), std::invalid_argument);
    CHECK(no_inflow.gained_m() == 0.0);
    CHECK(no_space.gained_m() == 0.0);
}
