#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/field2d.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/diffusion.hpp"
#include "sim/drainage.hpp"
#include "sim/erosion.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

// River deposition (sim/erosion.hpp) and the two layers (sim/evolution.hpp).

using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using lm::CommandKind;
using lm::CommandQueue;
using lm::World;

namespace {

// Ground of a profile made of the two layers.
World layered_profile(const std::vector<double>& bedrock, const std::vector<double>& sediment) {
    World world = profile_world(bedrock);
    for (int j = 0; j < 3; ++j) {
        for (std::size_t i = 0; i < sediment.size(); ++i) {
            world.sediment(static_cast<int>(i), j) = sediment[i];
        }
    }
    return world;
}

std::vector<double> middle_sediment(const World& world) {
    std::vector<double> row;
    for (int i = 0; i < world.sediment.nx(); ++i) {
        row.push_back(world.sediment(i, 1));
    }
    return row;
}

double least_sediment(const World& world) {
    const auto values = world.sediment.values();
    return *std::min_element(values.begin(), values.end());
}

double total_sediment(const World& world) {
    double sum = 0.0;
    for (const double thickness : world.sediment.values()) {
        sum += thickness;
    }
    return sum;
}

}  // namespace

TEST_CASE("a short channel with deposition, by hand", "[sim][deposition]") {
    // Heights 100, 110, 120 along each row, west edge an outlet, no uplift.
    // F = 1, g = 1, and N is 2 for the middle cell and 1 for the east one, so
    // a = 1/2 and 1. The converged step solves
    //   z1 = (110 + E2 / 3 + (2/3) * 100) / (5/3),  E2 = 120 - z2
    //   z2 = (120 + (1/2) z1) / (3/2)
    // which gives z1 = 106.875 and z2 = 115.625, so E2 = 4.375. The passes find
    // E2 = 14/3 and then 196/45, 14/45 less. That change is -1/15 of the one before (the
    // 14/3 themselves, from 0), so THE SWING gives the third pass
    //   196/45 + (14/45) * (1/15) / (1 + 1/15) = 4.375,
    // and its heights are the solution. It moves z1 by 58 mm, so a fourth pass, which
    // changes nothing, ends it. Without THE SWING the sixth is the first to change less
    // than 1e-5 of the first change.
    World world = profile_world({100, 110, 120});
    const lm::StepReport report =
        step_once(world, west_outlet, one_material(100.0, 0.0, 1.0, 1.0));
    CHECK(report.passes == 4);
    CHECK(world.elevation()(0, 1) == 100.0);
    CHECK(world.elevation()(1, 1) == Approx(106.875).epsilon(0).margin(1e-11));
    CHECK(world.elevation()(2, 1) == Approx(115.625).epsilon(0).margin(1e-11));
    // 3 rows of what both cells lost, times dx2, from the final heights.
    const double lost = (110.0 - world.elevation()(1, 1)) + (120.0 - world.elevation()(2, 1));
    CHECK(report.delivered_m3 == Approx(3 * lost * 1e4).epsilon(1e-12));
    CHECK(report.eroded_m3 == Approx(report.delivered_m3).epsilon(1e-12));
    CHECK(report.deposited_m3 == 0.0);
    CHECK(report.eroded_cells == 6);
    CHECK(report.lowest_flux_m == 0.0);
    CHECK(total_sediment(world) == 0.0);
}

TEST_CASE("the passes stop at 1e-5 of the first change, on a longer channel by hand",
          "[sim][deposition]") {
    // As above with five cells, a = 1/4, 1/3, 1/2 and 1. The exact solution of
    //   (1 + a + F) z = (1 + a) h_up + a q + F b
    // is z = 107 1/12, 115 5/6, 125 5/16 and 135 5/48. By the rules of PASSES, worked out
    // apart from the program, the passes change a height by at most 1, 0.40, 0.081, 4.6e-3,
    // 5.0e-4, 3.2e-5 and 4.3e-6 of the first change: the seventh is the first within 1e-5,
    // where 1e-4 would stop at the sixth, and without THE SWING it takes nine.
    World world = profile_world({100, 110, 120, 130, 140});
    const lm::StepReport report =
        step_once(world, west_outlet, one_material(100.0, 0.0, 1.0, 1.0));
    CHECK(report.passes == 7);
    CHECK(world.elevation()(1, 1) == Approx(107.0 + 1.0 / 12.0).epsilon(0).margin(5e-5));
    CHECK(world.elevation()(2, 1) == Approx(115.0 + 5.0 / 6.0).epsilon(0).margin(5e-5));
    CHECK(world.elevation()(3, 1) == Approx(125.0 + 5.0 / 16.0).epsilon(0).margin(5e-5));
    CHECK(world.elevation()(4, 1) == Approx(135.0 + 5.0 / 48.0).epsilon(0).margin(5e-5));
}

TEST_CASE("a flat reach below a steep one is raised, and the rise is sediment",
          "[sim][deposition]") {
    World world = profile_world({100, 100.5, 150});
    const lm::StepReport report =
        step_once(world, west_outlet, one_material(100.0, 0.0, 1.0, 1.0));
    CHECK(report.deposited_cells == 3);
    CHECK(report.eroded_cells == 3);
    CHECK(world.bedrock(1, 1) == 100.5);
    CHECK(world.sediment(1, 1) == Approx(2.907).margin(0.01));
    CHECK(world.sediment(2, 1) == 0.0);
    CHECK(world.bedrock(2, 1) < 150.0);
    CHECK(report.eroded_m3 - report.deposited_m3 == Approx(report.delivered_m3).epsilon(1e-12));
}

TEST_CASE("rivers take sediment first, then bedrock", "[sim][deposition]") {
    // Without deposition, from ground 100, 110, 120: the cells fall by 5 and 7.5 m.
    SECTION("sediment enough for the fall") {
        World world = layered_profile({100, 100, 100}, {0, 10, 20});
        step_once(world, west_outlet, mean_erosion);
        CHECK(middle_row(world) == std::vector<double>{100, 100, 100});
        CHECK(middle_sediment(world) == std::vector<double>{0, 5, 12.5});
    }
    SECTION("sediment too thin") {
        World world = layered_profile({100, 108, 119}, {0, 2, 1});
        step_once(world, west_outlet, mean_erosion);
        CHECK(middle_row(world) == std::vector<double>{100, 105, 112.5});
        CHECK(middle_sediment(world) == std::vector<double>{0, 0, 0});
    }
    SECTION("uplift raises bedrock only") {
        World world = layered_profile({100, 100, 100}, {0, 10, 20});
        world.forcing.uplift_m_per_yr = 2.0;
        step_once(world, west_outlet, mean_erosion);
        // Ground uplifted to 112 and 122, then 106 and 114.
        CHECK(middle_row(world) == std::vector<double>{100, 102, 102});
        CHECK(middle_sediment(world) == std::vector<double>{0, 4, 12});
    }
}

TEST_CASE("creep takes sediment first, and what it puts down is sediment",
          "[sim][deposition]") {
    // A thin and a thick sediment cap on two peaks of a flat map.
    World world = flat_world(12, 6, 10.0);
    world.bedrock(3, 3) = 20.0;
    world.sediment(3, 3) = 0.25;
    world.bedrock(8, 3) = 20.0;
    world.sediment(8, 3) = 15.0;
    // D dt / dx^2 = 0.1: one substep.
    step_once(world, all_outlet, no_erosion, year, {1000.0});
    // The first peak lost 4 * 0.1 * 10.25 = 4.1 m: all its sediment, then rock.
    CHECK(world.sediment(3, 3) == 0.0);
    CHECK(world.bedrock(3, 3) == Approx(16.15).epsilon(1e-12));
    // The second lost 4 * 0.1 * 25 = 10 m, all of it sediment.
    CHECK(world.bedrock(8, 3) == 20.0);
    CHECK(world.sediment(8, 3) == Approx(5.0).epsilon(1e-12));
    // Their neighbours gained sediment.
    CHECK(world.bedrock(4, 3) == 10.0);
    CHECK(world.sediment(4, 3) == Approx(1.025).epsilon(1e-12));
    CHECK(world.bedrock(7, 3) == 10.0);
    CHECK(world.sediment(7, 3) == Approx(2.5).epsilon(1e-12));
}

TEST_CASE("with deposition and creep the ledger closes, also once uplift stops",
          "[sim][deposition]") {
    const lm::Config config = terrain_config();
    for (const double n : {1.0, 0.5, 2.0}) {
        CAPTURE(n);
        World world = lm::generate_world(config);
        CommandQueue commands;
        commands.push({14'000.0 * year, CommandKind::set_uplift_rate, 0.0});
        const lm::RunResult result = lm::run(
                world, commands, config.boundary,
                {one_material(1e-4, 0.5, n, 1.0), {0.5}, test_delta, no_slides}, 700.0 * year, 40);
        CAPTURE(result.rock.residual(), result.rock_limit_m3, result.most_passes,
                result.lowest_flux_m);
        CHECK(result.rock_balances());
        CHECK(result.deposited_cells > 100);
        CHECK(result.eroded_cells > 4000);
        CHECK(result.most_passes > 1);
        CHECK(result.most_passes <= lm::max_deposition_passes);
        CHECK(result.unconverged_cells == 0);
        CHECK(least_sediment(world) >= 0.0);
        CHECK(total_sediment(world) > 0.0);
        // What left is what was eroded and not put down again, less what lakes kept.
        CHECK(result.eroded_m3.value() - result.deposited_m3.value() ==
              Approx(result.delivered_m3.value() + result.lake_river_m3.value()).epsilon(1e-9));
        // NEGATIVE FLUX has no proven bound (THE SWING). Here it is no further below 0 than
        // heights would allow that are all off by the tolerance of a 0.7 m rise.
        CHECK(result.lowest_flux_m >= -lm::deposition_tolerance * 0.7 * (64 * 48));
        const double dx2 = world.bedrock.dx() * world.bedrock.dx();
        CHECK(result.rock_limit_m3 < 1e-6 * 0.001 * 700.0 * dx2);
    }
}

TEST_CASE("with deposition, a run saved and continued gives the same world as one run",
          "[sim][deposition]") {
    const lm::Config config = terrain_config();
    const lm::ErosionConfig erosion = one_material(1e-4, 0.5, 1.0, 1.0);
    const lm::HillslopeConfig creep{0.5};
    World whole = lm::generate_world(config);
    World first = whole;
    CommandQueue none;
    lm::run(whole, none, config.boundary, {erosion, creep, test_delta, no_slides}, 700.0 * year,
            30);
    lm::run(first, none, config.boundary, {erosion, creep, test_delta, no_slides}, 700.0 * year,
            13);
    REQUIRE(total_sediment(first) > 0.0);
    World second = save_and_load(first, "deposition_split.lmsnap");
    lm::run(second, none, config.boundary, {erosion, creep, test_delta, no_slides}, 700.0 * year,
            17);
    check_same(second, whole);
}

TEST_CASE("the heights that the passes end at solve the equation with their own flux",
          "[sim][deposition]") {
    // The load that a pass took need not be the FLUX of any heights (THE SWING), so the end
    // is checked against the equation itself: n = 1 and one material, so that
    // (1 + a + F) h = (1 + a) h_up + a q + F b, or h = h_dep where that is not above b.
    const lm::Config config = terrain_config();
    const lm::Field2D<double> ground = lm::generate_world(config).elevation();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(ground, config.boundary, 0.0, 1.0, timings);
    const lm::Field2D<double> sediment(ground.nx(), ground.ny(), ground.dx());
    for (const double g : {1.0, 4.0, 10.0}) {
        CAPTURE(g);
        lm::Field2D<double> h = ground;
        lm::RawVector<double> q_in;
        lm::LakeGroups no_lakes;
        // A rise above any first change, so that the tolerance is known: 1 mm.
        const double rise_m = 1e-3 / lm::deposition_tolerance;
        const lm::ErosionReport report = lm::erode_and_deposit(
            h, ground, sediment, water.fill, water.routing, water.drainage.area_m2,
            water.drainage.upstream_cells,
            {.k_dt = 0.1, .m = 0.5, .n = 1.0, .g = g, .rise_m = rise_m, .k_dt_sediment = 0.1,
             .g_sediment = g},
            q_in, no_lakes);
        CHECK(report.passes > 3);
        // The flux of the final heights, added up here: q_in could be the load of a pass.
        std::vector<double> q(h.size(), 0.0);
        const auto& stack = water.routing.stack;
        for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
            const std::uint32_t r = water.routing.receiver.values()[*it];
            if (r != *it) {
                q[r] += q[*it] + (ground.values()[*it] - h.values()[*it]);
            }
        }
        double most_m = 0.0;
        double largest_change_m = 0.0;
        std::size_t raised = 0;
        for (std::uint32_t c = 0; c < h.size(); ++c) {
            const std::uint32_t r = water.routing.receiver.values()[c];
            if (r == c || water.fill.holds_level(c)) {
                continue;
            }
            const int nx = h.nx();
            const bool diagonal =
                c % static_cast<unsigned>(nx) != r % static_cast<unsigned>(nx) &&
                c / static_cast<unsigned>(nx) != r / static_cast<unsigned>(nx);
            const double d = (diagonal ? std::sqrt(2.0) : 1.0) * h.dx();
            const double b =
                water.fill.holds_level(r) ? water.fill.filled.values()[r] : h.values()[r];
            const double a = g / water.drainage.upstream_cells.values()[c];
            const double f = 0.1 * std::sqrt(water.drainage.area_m2.values()[c]) / d;
            const double up = ground.values()[c];
            const double deposit_only = up + a * q[c] / (1.0 + a);
            const double solved = deposit_only <= b
                                      ? deposit_only
                                      : ((1.0 + a) * up + a * q[c] + f * b) / (1.0 + a + f);
            most_m = std::max(most_m, std::abs(h.values()[c] - solved));
            largest_change_m = std::max(largest_change_m, std::abs(h.values()[c] - up));
            raised += h.values()[c] > up ? 1 : 0;
        }
        CAPTURE(report.passes, most_m, largest_change_m, raised);
        CHECK(largest_change_m > 10.0);
        CHECK(largest_change_m < rise_m);
        CHECK(raised > 20);
        CHECK(most_m < 2e-3);
    }
}

TEST_CASE("passes that do not converge refuse the step and leave the world alone",
          "[sim][deposition]") {
    const lm::Config config = terrain_config();
    World world = lm::generate_world(config);
    world.sediment.fill(0.5);
    const World before = world;
    lm::ErosionConfig erosion = one_material(1e-2, 0.5, 1.0, 10.0);
    erosion.k_sediment = 1e-6;  // far harder than the rock
    CHECK_THROWS_WITH(step_once(world, config.boundary, erosion, 10'000.0 * year, {0.5}),
                      ContainsSubstring("did not converge in 100 passes"));
    check_same(world, before);
}

TEST_CASE("without deposition, creep on two layers gives the ground M3 gave",
          "[sim][deposition]") {
    // M3 kept one layer: erosion and then creep changed it. The same pieces on a
    // bare field are the reference. Splitting into layers rounds differently, so
    // the ground agrees only within rounding. M3 had no lakes that kept anything,
    // so the start is the filled surface, with no lake cell at any step (S30),
    // lifted above sea level, since a sea keeps sediment since S32.
    const lm::Config config = terrain_config();
    const lm::ErosionConfig erosion = one_material(1e-4, 0.5, 1.0);
    const lm::HillslopeConfig creep{0.5};
    const double dt_yr = 700.0;
    World world = lm::generate_world(config);
    world.bedrock = lm::fill_depressions(world.elevation(), config.boundary).filled;
    lift_above_sea(world);
    lm::Field2D<double> reference = world.elevation();
    lm::RawVector<double> space(reference.size());
    int compared = 0;
    for (int step = 0; step < 6; ++step) {
        const lm::DepressionFill fill = lm::fill_depressions(reference, config.boundary);
        if (lm::summarise_lakes(fill).cells > 0) {
            break;  // creep and erosion made a pit: from here lakes fill
        }
        ++compared;
        const lm::FlowRouting routing = lm::route_flow(reference, fill);
        const lm::Drainage drainage =
            lm::accumulate_drainage(routing, fill, world.forcing.rain_m_per_yr);
        for (std::size_t k = 0; k < reference.size(); ++k) {
            if (fill.base_level.values()[k] == 0) {
                reference.values()[k] += world.forcing.uplift_m_per_yr * dt_yr;
            }
        }
        erode_without_deposition(reference, fill, routing, drainage.area_m2, erosion.k * dt_yr,
                               erosion.m, erosion.n);
        lm::diffuse_hillslope(reference, fill, creep.diffusivity_m2_per_yr * dt_yr, space);
        step_once(world, config.boundary, erosion, dt_yr * year, creep);
    }
    CHECK(compared >= 1);
    CHECK(total_sediment(world) > 0.0);
    const lm::Field2D<double> ground = world.elevation();
    double largest = 0.0;
    for (std::size_t k = 0; k < ground.size(); ++k) {
        largest = std::max(largest, std::abs(ground.values()[k] - reference.values()[k]));
    }
    CHECK(largest < 1e-9);
}

TEST_CASE("a little uplift never asks for more passes than none", "[sim][deposition]") {
    const lm::Field2D<double> ground = profile_world({100, 110, 120}).elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    const lm::Drainage drainage = lm::accumulate_drainage(routing, fill, 1.0);
    const auto erode = [&](double rise_m, lm::Field2D<double>& surface) {
        lm::RawVector<double> q_in;
        lm::LakeGroups no_lakes;
        const lm::ErosionLaw law{.k_dt = 0.01, .m = 0.5, .g = 1.0, .rise_m = rise_m,
                                 .k_dt_sediment = 0.01, .g_sediment = 1.0};
        const lm::Field2D<double> bare(ground.nx(), ground.ny(), ground.dx());
        return lm::erode_and_deposit(surface, ground, bare, fill, routing, drainage.area_m2,
                                     drainage.upstream_cells, law, q_in, no_lakes);
    };
    lm::Field2D<double> none = ground;
    lm::Field2D<double> little = ground;
    const lm::ErosionReport without = erode(0.0, none);
    const lm::ErosionReport with = erode(1e-30, little);
    CHECK(without.passes > 1);
    CHECK(with.passes == without.passes);
    CHECK(std::ranges::equal(little.values(), none.values()));
}

TEST_CASE("erode_and_deposit refuses what it cannot use, and gives up on passes",
          "[sim][deposition]") {
    // A long channel with an area and cell counts made up: N = 1 everywhere, so
    // a = g, as if every cell's whole flux were put down at once.
    std::vector<double> profile;
    for (int i = 0; i < 200; ++i) {
        profile.push_back(100.0 + i);
    }
    World world = profile_world(profile);
    const lm::Field2D<double> ground = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    lm::Field2D<double> area(200, 3, 100.0);
    area.fill(1.0);
    lm::Field2D<std::uint32_t> cells(200, 3, 100.0);
    cells.fill(1);
    lm::RawVector<double> q_in;
    lm::LakeGroups no_lakes;
    const auto call = [&](const lm::ErosionLaw& law, const lm::Field2D<std::uint32_t>& n) {
        lm::Field2D<double> surface = ground;
        lm::erode_and_deposit(surface, ground, world.sediment, fill, routing, area, n, law, q_in,
                              no_lakes);
    };
    const lm::ErosionLaw good{.k_dt = 100.0, .m = 0.0, .n = 1.0, .g = 0.0,
                              .k_dt_sediment = 100.0, .g_sediment = 0.0};
    CHECK_NOTHROW(call(good, cells));
    lm::ErosionLaw law = good;
    law.g = -1.0;
    CHECK_THROWS_AS(call(law, cells), std::invalid_argument);
    law.g = 11.0;
    CHECK_THROWS_AS(call(law, cells), std::invalid_argument);
    law = good;
    law.g_sediment = 11.0;
    CHECK_THROWS_AS(call(law, cells), std::invalid_argument);
    law = good;
    law.k_dt_sediment = -1.0;  // as a law without it has
    CHECK_THROWS_AS(call(law, cells), std::invalid_argument);
    law = good;
    law.rise_m = -1.0;
    CHECK_THROWS_AS(call(law, cells), std::invalid_argument);
    CHECK_THROWS_AS(call(good, lm::Field2D<std::uint32_t>(3, 3, 100.0)), std::invalid_argument);
    law = good;
    law.g = 10.0;
    law.g_sediment = 10.0;
    CHECK_THROWS_WITH(call(law, cells), ContainsSubstring("did not converge in 100 passes"));
}
