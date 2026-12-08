// Lakes fill (S30): the groups and what FILLING does to them, from sim/lakes.hpp.
#include <algorithm>
#include <cstddef>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/hash.hpp"

#include "core/field2d.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/lakes.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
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
        : world(profile_world(profile)),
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

}  // namespace

TEST_CASE("the lake cells with one exit are one group, with the room of their depth",
          "[sim][lakes]") {
    Basin b(basin_profile, west_outlet);
    REQUIRE_FALSE(b.groups.empty());
    const std::size_t g = static_cast<std::size_t>(b.groups.slot[b.cell(2)]);
    CHECK(b.groups.slot[b.cell(3)] == b.groups.slot[b.cell(2)]);
    CHECK(b.groups.exit[g] == b.cell(1));
    CHECK(b.groups.is_exit(b.cell(1)));
    CHECK(b.groups.exit_is_base[g] == 0);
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
    CHECK(b.groups.exit_is_base[g] == 1);
    CHECK(b.groups.exit[g] == b.cell(0));
    CHECK(b.groups.capacity[g] == Approx(2.0 * 5.0).epsilon(1e-14));  // 100 - (90 + 5)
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
            const lm::RunResult result = lm::run(world, none, config.boundary,
                                                 one_material(1e-4, 0.5, 1.0, g), {0.5},
                                                 test_delta, no_slides, 700.0 * year, 20);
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
    lm::run(whole, none, config.boundary, erosion, {0.5}, test_delta, no_slides, 700.0 * year, 10);
    lm::run(parts, none, config.boundary, erosion, {0.5}, test_delta, no_slides, 700.0 * year, 4);
    lm::run(parts, none, config.boundary, erosion, {0.5}, test_delta, no_slides, 700.0 * year, 6);
    CHECK(lm::hash_field(whole.bedrock) == lm::hash_field(parts.bedrock));
    CHECK(lm::hash_field(whole.sediment) == lm::hash_field(parts.sediment));
}

TEST_CASE("creep fills a lake and the lake never ends above its spill", "[sim][lakes]") {
    // Creep alone on a basin with a spill. The spill itself creeps down to the
    // outlet, so the lake follows it down; the cells never pass the first spill.
    World world = profile_world(basin_profile);
    lm::CommandQueue none;
    const lm::RunResult first =
        lm::run(world, none, west_outlet, no_erosion, {0.5}, test_delta, no_slides, 1000.0 * year,
                1);
    CHECK(first.lake_creep_m3.value() > 0.0);
    CHECK(world.sediment(2, 1) > 0.0);
    for (int step = 0; step < 30; ++step) {
        const lm::RunResult result =
            lm::run(world, none, west_outlet, no_erosion, {0.5}, test_delta, no_slides,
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
    // fill leaves a rounding short is full at the next step.)
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    lm::CommandQueue none;
    std::vector<char> was_shallow(world.bedrock.size(), 0);
    int stayed = 0;
    for (int step = 0; step < 40; ++step) {
        lm::run(world, none, config.boundary, one_material(1e-4, 0.5, 1.0, 1.0), {0.5}, test_delta,
                no_slides, 700.0 * year, 1);
        const lm::DepressionFill fill = lm::fill_depressions(world.elevation(), config.boundary);
        const auto depth = fill.lake_depth.values();
        for (std::size_t c = 0; c < depth.size(); ++c) {
            const bool shallow = depth[c] > 0.0 && depth[c] < 1e-9;
            stayed += (shallow && was_shallow[c] != 0) ? 1 : 0;
            was_shallow[c] = shallow ? 1 : 0;
        }
    }
    CHECK(stayed == 0);
}
