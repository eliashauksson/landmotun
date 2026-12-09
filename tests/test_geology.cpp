#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/evolution.hpp"
#include "sim/geology.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

// Layers of hard and soft rock (sim/geology.hpp).

using Catch::Approx;
using lm::World;

namespace {

// terrain_config with layers thin enough for a short run to cut through several.
lm::Config layered_config() {
    lm::Config config = terrain_config();
    config.geology = {.layer_thickness_m = 20.0,
                      .hard_fraction = 0.5,
                      .hard_k_factor = 0.1,
                      .dip_deg = 3.0,
                      .dip_direction_deg = 135.0,
                      .fold_amplitude_m = 50.0,
                      .fold_wavelength_m = 3000.0};
    return config;
}

// Gives a world level layers.
void add_layers(World& world, double thickness_m, double hard_fraction, double hard_k_factor) {
    const auto& grid = world.bedrock;
    world.geology.offset_m = lm::Field2D<double>(grid.nx(), grid.ny(), grid.dx());
    world.geology.salt = 12345;
    world.geology.layer_thickness_m = thickness_m;
    world.geology.hard_fraction = hard_fraction;
    world.geology.hard_k_factor = hard_k_factor;
}

lm::Field2D<double> factors(const World& world) {
    return lm::rock_k_factor(world.bedrock, world.geology);
}

}  // namespace

TEST_CASE("rock layers give hard and soft cells, by the layer a cell's surface is in",
          "[sim][geology]") {
    World world = flat_world(40, 3, 0.0);
    add_layers(world, 10.0, 0.5, 0.25);
    for (int i = 0; i < 40; ++i) {
        for (int j = 0; j < 3; ++j) {
            world.bedrock(i, j) = 10.0 * i - 195.0 + j;  // 40 bins, some below 0 m
        }
    }
    const lm::Field2D<double> factor = factors(world);
    std::set<double> seen;
    for (int i = 0; i < 40; ++i) {
        seen.insert(factor(i, 0));
        CHECK(factor(i, 1) == factor(i, 0));  // the same bin, 1 m higher
        CHECK(factor(i, 2) == factor(i, 0));
    }
    CHECK(seen == std::set<double>{0.25, 1.0});

    world.geology.hard_fraction = 0.0;
    CHECK(std::ranges::all_of(factors(world).values(), [](double f) { return f == 1.0; }));
    world.geology.hard_fraction = 1.0;
    CHECK(std::ranges::all_of(factors(world).values(), [](double f) { return f == 0.25; }));
    // Another salt, other layers.
    world.geology.hard_fraction = 0.5;
    world.geology.salt = 54321;
    CHECK_FALSE(std::ranges::equal(factors(world).values(), factor.values()));
}

TEST_CASE("uplift raises a cell's bedrock and lowers its offset by the same", "[sim][geology]") {
    // With the map, and as a world without one rises. The west edge is outlet
    // cells that are not sea: they rise by nothing.
    for (const bool mapped : {true, false}) {
        CAPTURE(mapped);
        World world = lm::generate_world(layered_config());
        lift_above_sea(world);
        if (mapped) {
            world.uplift_factor = lm::Field2D<double>(world.bedrock.nx(), world.bedrock.ny(),
                                                      world.bedrock.dx());
            world.uplift_factor.fill(0.5);
        }
        const World before = world;
        for (int step = 0; step < 20; ++step) {
            step_once(world, west_outlet, no_erosion, 1000.0 * year);
        }
        const double rise = mapped ? 10.0 : 20.0;
        const int j = world.bedrock.ny() / 2;
        CHECK(world.geology.offset_m(0, j) == before.geology.offset_m(0, j));
        CHECK(world.geology.offset_m(5, j) == Approx(before.geology.offset_m(5, j) - rise));
        // So the layers go with the rock (to rounding: a cell at a bin's edge may
        // flip), and still do when the edge that was an outlet is closed.
        for (int step = 0; step < 20; ++step) {
            step_once(world, west_closed, no_erosion, 1000.0 * year);
        }
        const lm::Field2D<double> was = factors(before);
        const lm::Field2D<double> is = factors(world);
        std::size_t changed = 0;
        for (std::size_t k = 0; k < is.size(); ++k) {
            changed += is.values()[k] != was.values()[k] ? 1 : 0;
        }
        CHECK(changed <= 2);
    }
}

TEST_CASE("the offsets tilt and fold the layers", "[sim][geology]") {
    const lm::Field2D<double> grid(8, 6, 100.0);
    lm::GeologyConfig config{10.0, 0.5, 0.5, 45.0, 90.0, 0.0, 1000.0};
    const lm::Geology east = lm::make_geology(grid, 3, config);
    CHECK(east.offset_m(7, 0) - east.offset_m(0, 0) == Approx(700.0));  // down to the east
    CHECK(east.offset_m(0, 5) - east.offset_m(0, 0) == Approx(0.0).margin(1e-9));
    config.dip_direction_deg = 0.0;
    const lm::Geology north = lm::make_geology(grid, 3, config);
    CHECK(north.offset_m(0, 5) - north.offset_m(0, 0) == Approx(500.0));

    config.dip_deg = 0.0;
    config.fold_amplitude_m = 100.0;
    const lm::Geology folded = lm::make_geology(grid, 3, config);
    CHECK(std::ranges::any_of(folded.offset_m.values(), [](double z) { return z != 0.0; }));
    CHECK(std::ranges::all_of(folded.offset_m.values(),
                              [](double z) { return std::abs(z) <= 71.0; }));
    // Of the seed alone: made again it is the same, and another seed's differs.
    CHECK(std::ranges::equal(lm::make_geology(grid, 3, config).offset_m.values(),
                             folded.offset_m.values()));
    const lm::Geology other = lm::make_geology(grid, 4, config);
    CHECK(other.salt != folded.salt);
    CHECK_FALSE(std::ranges::equal(other.offset_m.values(), folded.offset_m.values()));

    // No hard layers, or hard rock like the rest: uniform.
    config.hard_fraction = 0.0;
    CHECK(lm::make_geology(grid, 3, config).uniform());
    config.hard_fraction = 0.5;
    config.hard_k_factor = 1.0;
    CHECK(lm::make_geology(grid, 3, config).uniform());
    config.hard_k_factor = 0.5;
    // A wavelength the noise cannot take matters only with folds.
    config.fold_wavelength_m = 1e-14;
    CHECK_THROWS_AS(lm::make_geology(grid, 3, config), std::invalid_argument);
    config.fold_amplitude_m = 0.0;
    CHECK_NOTHROW(lm::make_geology(grid, 3, config));
    config.layer_thickness_m = 0.0;
    CHECK_THROWS_AS(lm::make_geology(grid, 3, config), std::invalid_argument);
}

TEST_CASE("each cell erodes at its own rock's k", "[sim][geology]") {
    // One step, m = 0, dt = 1 year, k = 100, dx = 100: F is the cell's factor, and
    // cell 1 ends at (110 + F * 100) / (1 + F). Hard rock has factor 0.25.
    World start = flat_world(2, 3, 100.0);
    for (int j = 0; j < 3; ++j) {
        start.bedrock(1, j) = 110.0;
    }
    start.forcing = {0.0, 1.0};
    add_layers(start, 1000.0, 0.5, 0.25);
    std::set<double> seen;
    for (int bin = 0; bin < 20; ++bin) {
        World world = start;
        world.geology.offset_m.fill(1000.0 * bin);
        const double f = factors(world)(1, 1);
        seen.insert(f);
        step_once(world, west_outlet, mean_erosion);
        CHECK(world.bedrock(1, 1) == Approx((110.0 + f * 100.0) / (1.0 + f)).epsilon(1e-14));
    }
    CHECK(seen == std::set<double>{0.25, 1.0});
}

TEST_CASE("one step through a layer boundary is close to many short ones", "[sim][geology]") {
    // As above, with the boundary 0.2 m under the surface of cell 1 and about
    // three times that cut. From soft rock into hard and from hard into soft.
    World start = flat_world(2, 3, 100.0);
    for (int j = 0; j < 3; ++j) {
        start.bedrock(1, j) = 110.0;
    }
    start.forcing = {0.0, 1.0};
    add_layers(start, 1000.0, 0.5, 1.0 / 3.0);
    std::set<double> seen;
    for (int bin = 1; bin < 40; ++bin) {
        World once = start;
        once.geology.offset_m.fill(1000.0 * bin + 0.2 - 110.0);
        const std::int64_t layer = lm::rock_layer(once.geology, 1000.0 * bin + 0.2);
        const double above = lm::layer_k_factor(once.geology, layer);
        const double below = lm::layer_k_factor(once.geology, layer - 1);
        if (above == below || !seen.insert(above).second) {
            continue;
        }
        CAPTURE(above, below);
        const double k = above == 1.0 ? 5.0 : 15.0;
        World often = once;
        step_once(once, west_outlet, one_material(k, 0.0, 1.0));
        for (int step = 0; step < 1000; ++step) {
            step_once(often, west_outlet, one_material(k, 0.0, 1.0), year / 1000.0);
        }
        const double drop = 110.0 - often.bedrock(1, 1);
        CHECK(drop > 0.25);  // past the boundary
        CHECK(once.bedrock(1, 1) == Approx(often.bedrock(1, 1)).margin(0.05 * drop));
    }
    CHECK(seen.size() == 2);
}

TEST_CASE("harder rock makes a steady slope steeper, by its factor", "[sim][geology][analytic]") {
    // Steady: factor * k A^m S^n = U.
    constexpr int cells = 12;
    constexpr double uplift = 0.001;
    constexpr double dx = 100.0;
    constexpr double k = 1e-4;
    constexpr double factor = 0.2;
    for (const double n : {1.0, 2.0}) {
        CAPTURE(n);
        std::vector<double> profile;
        for (int i = 0; i < cells; ++i) {
            profile.push_back(100.0 + i);
        }
        World world = profile_world(profile);
        world.forcing = {uplift, 1.0};
        add_layers(world, 50.0, 1.0, factor);
        for (int step = 0; step < 1500; ++step) {
            step_once(world, west_outlet, one_material(k, 0.5, n), 10'000.0 * year);
        }
        const std::vector<double> row = middle_row(world);
        for (std::size_t i = 1; i < row.size(); ++i) {
            const double area = static_cast<double>(cells - i) * dx * dx;
            const double slope = (row[i] - row[i - 1]) / dx;
            CHECK(factor * k * std::sqrt(area) * std::pow(slope, n) ==
                  Approx(uplift).epsilon(1e-6));
        }
    }
}

TEST_CASE("layers that are all soft give uniform rock's result bit for bit", "[sim][geology]") {
    const lm::Config config = layered_config();
    const lm::ErosionConfig erosion{1e-4, 0.5, 1.0, 0.5, 3e-4, 0.25};
    World layered = lm::generate_world(config);
    layered.geology.hard_fraction = 0.0;
    World uniform = layered;
    uniform.geology = {};
    lm::CommandQueue none;
    for (World* world : {&layered, &uniform}) {
        lm::run(*world, none, config.boundary, erosion, {0.5}, test_delta, no_slides, 700.0 * year,
                20);
    }
    CHECK(std::ranges::equal(layered.bedrock.values(), uniform.bedrock.values()));
    CHECK(std::ranges::equal(layered.sediment.values(), uniform.sediment.values()));
}

TEST_CASE("with rock layers the ledger closes and a split run matches", "[sim][geology]") {
    const lm::Config config = layered_config();
    const lm::ErosionConfig erosion{1e-4, 0.5, 1.0, 0.5, 3e-4, 0.25};
    const lm::HillslopeConfig creep{0.5};
    World whole = lm::generate_world(config);
    World first = whole;
    World uniform = whole;
    uniform.geology = {};
    lm::CommandQueue none;
    const auto run = [&](World& world, std::int64_t steps) {
        return lm::run(world, none, config.boundary, erosion, creep, test_delta, no_slides,
                       700.0 * year,
                       steps);
    };
    const lm::RunResult result = run(whole, 30);
    CAPTURE(result.rock.residual(), result.rock_limit_m3);
    CHECK(result.rock_balances());
    run(uniform, 30);
    CHECK_FALSE(std::ranges::equal(uniform.bedrock.values(), whole.bedrock.values()));

    run(first, 13);
    World second = save_and_load(first, "geology_split.lmsnap");
    check_same(second, first);
    run(second, 17);
    check_same(second, whole);
}

TEST_CASE("a snapshot holds all of the rock layers or none", "[sim][geology]") {
    const World world = lm::generate_world(layered_config());
    const lm::Snapshot good = lm::to_snapshot(world, "");
    const auto load = [](const lm::Snapshot& snapshot) {
        return lm::world_from_snapshot(snapshot, {}).world;
    };
    check_same(load(good), world);

    // What a world without layers saves, as every file before S34: uniform rock.
    World uniform = world;
    uniform.geology = {};
    const lm::Snapshot none = lm::to_snapshot(uniform, "");
    CHECK(none.find(lm::geology_offset_name) == nullptr);
    CHECK(none.find_scalar(lm::geology_salt_name) == nullptr);
    CHECK(load(none).geology.uniform());
    CHECK(lm::world_difference(uniform, world).value_or("same") == "geology");

    lm::Snapshot part = good;
    std::erase_if(part.scalars,
                  [](const lm::NamedScalar& s) { return s.name == lm::geology_salt_name; });
    CHECK_THROWS_AS(load(part), std::invalid_argument);

    const auto with_scalar = [&good](const std::string& name, double value) {
        lm::Snapshot changed = good;
        for (lm::NamedScalar& scalar : changed.scalars) {
            if (scalar.name == name) {
                scalar.value = value;
            }
        }
        return changed;
    };
    CHECK_THROWS_AS(load(with_scalar(lm::geology_salt_name, 1.5)), std::invalid_argument);
    CHECK_THROWS_AS(load(with_scalar(lm::geology_salt_name, 4294967296.0)), std::invalid_argument);
    CHECK_THROWS_AS(load(with_scalar(lm::geology_thickness_name, 0.0)), std::invalid_argument);
    CHECK_THROWS_AS(load(with_scalar(lm::geology_hard_fraction_name, 2.0)), std::invalid_argument);
    CHECK_THROWS_AS(load(with_scalar(lm::geology_hard_k_factor_name, 0.0)), std::invalid_argument);
}

TEST_CASE("advance refuses rock layers on another grid before anything changes",
          "[sim][geology]") {
    World world = lm::generate_world(layered_config());
    world.geology.offset_m = lm::Field2D<double>(3, 3, world.bedrock.dx());
    const World before = world;
    CHECK_THROWS_AS(step_once(world, west_closed, no_erosion), std::invalid_argument);
    check_same(world, before);
}
