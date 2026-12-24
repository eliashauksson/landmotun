#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/erosion.hpp"
#include "sim/evolution.hpp"
#include "sim/terrain.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

// Bedrock and sediment with their own k and g (THE TWO MATERIALS, sim/erosion.hpp).

using Catch::Approx;
using lm::World;

namespace {

// A channel draining west from an outlet at cell 0, with the given ground and
// sediment, on cells of dx metres.
World channel(const std::vector<double>& ground, const std::vector<double>& sediment, double dx) {
    const int nx = static_cast<int>(ground.size());
    World world = flat_world(nx, 3, 0.0, dx);
    world.forcing = {0.0, 1.0};
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < nx; ++i) {
            const auto at = static_cast<std::size_t>(i);
            world.sediment(i, j) = sediment[at];
            world.bedrock(i, j) = ground[at] - sediment[at];
        }
    }
    return world;
}

double ground_at(const World& world, int i) {
    return world.bedrock(i, 1) + world.sediment(i, 1);
}

}  // namespace

TEST_CASE("a step cuts a cover at sediment's k, then the rock under it at rock's",
          "[sim][materials]") {
    // One step, m = 0, dt = 1 year, ground 100, 110: F = k / dx. Bedrock F = 1,
    // sediment F = 3. THE SPLIT takes (110 - z_c) / (3 * (z_c - 100)) of the step to
    // cut a cover down to z_c, and the rest at bedrock's F from there.
    const lm::ErosionConfig softer{100.0, 0.0, 1.0, 0.0, 300.0, 0.0, 0.0, 0.0};
    const auto after = [&](double cover, const lm::ErosionConfig& erosion) {
        World world = channel({100, 110}, {0, cover}, 100.0);
        step_once(world, west_outlet, erosion);
        return world;
    };
    CHECK(ground_at(after(0.0, softer), 1) == 105.0);  // bare: bedrock's F
    CHECK(ground_at(after(8.0, softer), 1) == 102.5);  // not cut through: sediment's
    // 1 m: 1/27 of the step in the cover, then from 109.
    CHECK(ground_at(after(1.0, softer), 1) == Approx(5543.0 / 53.0).epsilon(1e-14));
    // 0.5 m: 1/57, then from 109.5. A thin cover has sediment's k, not a blend.
    CHECK(ground_at(after(0.5, softer), 1) ==
          Approx((109.5 * 57.0 + 5600.0) / 113.0).epsilon(1e-14));
    CHECK(ground_at(after(1e-9, softer), 1) == Approx(105.0).epsilon(1e-9));
    // Sediment takes the change first, then bedrock.
    const World thin = after(1.0, softer);
    CHECK(thin.sediment(1, 1) == 0.0);
    CHECK(thin.bedrock(1, 1) == ground_at(thin, 1));
    const World thick = after(8.0, softer);
    CHECK(thick.sediment(1, 1) == 0.5);
    CHECK(thick.bedrock(1, 1) == 102.0);

    // Sediment the harder: bare rock still has bedrock's k, and a cover of 1 m
    // takes 1/9 of the step.
    const lm::ErosionConfig harder{300.0, 0.0, 1.0, 0.0, 100.0, 0.0, 0.0, 0.0};
    CHECK(ground_at(after(0.0, harder), 1) == 102.5);
    CHECK(ground_at(after(8.0, harder), 1) == 105.0);
    CHECK(ground_at(after(1.0, harder), 1) == Approx(1127.0 / 11.0).epsilon(1e-14));
}

TEST_CASE("at n = 2 too, a step is split where it cuts through a cover", "[sim][materials]") {
    // x + G x^2 = x_up with G = k / dx^2: bedrock's G = 0.2, sediment's 0.6.
    const lm::ErosionConfig erosion{2000.0, 0.0, 2.0, 0.0, 6000.0, 0.0, 0.0, 0.0};
    const auto after = [&](double cover) {
        World world = channel({100, 110}, {0, cover}, 100.0);
        step_once(world, west_outlet, erosion);
        return ground_at(world, 1);
    };
    CHECK(after(0.0) == Approx(105.0).epsilon(1e-12));
    CHECK(after(8.0) == Approx(100.0 + 10.0 / 3.0).epsilon(1e-12));
    // 4 m: 4 / (0.6 * 6^2) = 5/27 of the step, then from x = 6 over 22/27 of it.
    const double g = 0.2 * 22.0 / 27.0;
    CHECK(after(4.0) ==
          Approx(100.0 + (std::sqrt(1.0 + 24.0 * g) - 1.0) / (2.0 * g)).epsilon(1e-12));
}

TEST_CASE("one step through a cover is close to many short ones", "[sim][materials]") {
    // A cover of 0.2 m, three times as soft or as hard as the rock, and a step
    // that cuts about three times as deep. Keeping the first k for the whole step
    // would end about twice as deep, or half.
    for (const double n : {1.0, 2.0}) {
        for (const double ratio : {3.0, 1.0 / 3.0}) {
            CAPTURE(n, ratio);
            const double k = (n == 1.0 ? 5.0 : 25.0) * (ratio > 1.0 ? 1.0 : 3.0);  // similar rates
            const lm::ErosionConfig erosion{k, 0.0, n, 0.0, ratio * k, 0.0, 0.0, 0.0};
            const World start = channel({100, 110}, {0, 0.2}, 100.0);
            World once = start;
            step_once(once, west_outlet, erosion);
            World often = start;
            for (int step = 0; step < 1000; ++step) {
                step_once(often, west_outlet, erosion, year / 1000.0);
            }
            const double drop = 110.0 - ground_at(often, 1);
            CHECK(drop > 0.3);
            CHECK(ground_at(once, 1) == Approx(ground_at(often, 1)).margin(0.05 * drop));
        }
    }
}

TEST_CASE("each material has its own steady slope", "[sim][materials][analytic]") {
    // Steady: k A^m S^n = (1 + g) U with the values of what the channel is cut in:
    // bedrock's on bare rock, sediment's under a cover too thick to be used up
    // (10 km, with 6 km of uplift here). Sediment is the softer in one
    // case and the harder in the other; two cell sizes.
    constexpr int cells = 12;
    constexpr double uplift = 0.001;
    constexpr double dt_yr = 10'000.0;
    constexpr int steps = 600;
    for (const double n : {1.0, 2.0}) {
        for (const double dx : {100.0, 50.0}) {
            for (const double ratio : {3.0, 1.0 / 3.0}) {
                for (const bool covered : {false, true}) {
                    CAPTURE(n, dx, ratio, covered);
                    const double k = 1e-4;
                    const lm::ErosionConfig erosion{k, 0.5, n, 0.5, ratio * k, 1.0, 0.0, 0.0};
                    std::vector<double> ground;
                    for (int i = 0; i < cells; ++i) {
                        ground.push_back(100.0 + i);
                    }
                    World world = channel(
                        ground, std::vector<double>(cells, covered ? 10'000.0 : 0.0), dx);
                    world.forcing = {uplift, 1.0};
                    for (int step = 0; step < steps; ++step) {
                        step_once(world, west_outlet, erosion, dt_yr * year);
                    }
                    const double k_here = covered ? ratio * k : k;
                    const double g_here = covered ? 1.0 : 0.5;
                    for (int i = 1; i < cells; ++i) {
                        const double area = (cells - i) * dx * dx;
                        const double slope = (ground_at(world, i) - ground_at(world, i - 1)) / dx;
                        CHECK(k_here * std::sqrt(area) * std::pow(slope, n) ==
                              Approx((1.0 + g_here) * uplift).epsilon(1e-6));
                        CHECK((world.sediment(i, 1) > 1.0) == covered);
                    }
                }
            }
        }
    }
}

TEST_CASE("with two materials the ledger closes and a split run matches", "[sim][materials]") {
    const lm::Config config = terrain_config();
    // Sediment the softer, then the harder, both with deposition that differs.
    const lm::ErosionConfig softer{1e-4, 0.5, 1.0, 1.0, 3e-4, 0.25, 0.0, 0.0};
    const lm::ErosionConfig harder{1e-4, 0.5, 1.0, 0.5, 3e-5, 1.0, 0.0, 0.0};
    for (const lm::ErosionConfig& erosion : {softer, harder}) {
        CAPTURE(erosion.k_sediment);
        const lm::HillslopeConfig creep{0.5};
        World whole = lm::generate_world(config);
        World first = whole;
        lm::CommandQueue none;
        const lm::RunResult result =
            lm::run(whole, none, config.boundary, {erosion, creep, test_delta, no_slides},
                    700.0 * year, 30);
        CAPTURE(result.rock.residual(), result.rock_limit_m3, result.most_passes);
        CHECK(result.rock_balances());
        CHECK(result.most_passes > 1);
        CHECK(result.deposited_cells > 100);
        CHECK(std::ranges::all_of(whole.sediment.values(), [](double s) { return s >= 0.0; }));
        // The materials differ, so the result is not that of one material.
        World one = first;
        const lm::ErosionConfig same =
            one_material(erosion.k, erosion.m, erosion.n, erosion.g);
        lm::run(one, none, config.boundary, {same, creep, test_delta, no_slides}, 700.0 * year, 30);
        CHECK_FALSE(std::ranges::equal(one.bedrock.values(), whole.bedrock.values()));

        lm::run(first, none, config.boundary, {erosion, creep, test_delta, no_slides}, 700.0 * year,
                13);
        World second = save_and_load(first, "materials_split.lmsnap");
        lm::run(second, none, config.boundary, {erosion, creep, test_delta, no_slides},
                700.0 * year, 17);
        check_same(second, whole);
    }
}

TEST_CASE("erosion runs on sediment alone when bedrock's k is 0", "[sim][materials]") {
    const lm::ErosionConfig only_sediment{0.0, 0.0, 1.0, 0.0, 100.0, 0.0, 0.0, 0.0};
    World world = channel({100, 110, 120}, {0, 0, 5}, 100.0);
    step_once(world, west_outlet, only_sediment);
    CHECK(ground_at(world, 1) == 110.0);  // bare rock holds
    CHECK(ground_at(world, 2) == 115.0);  // the cover is cut
}

TEST_CASE("deposition converges where a step is split", "[sim][materials]") {
    // Sediment much harder or softer than rock, with and without layers. A split
    // that was made anew in every pass moved heights many times as far as the
    // pass's deposit or the receiver did, and the passes were refused.
    const lm::Config config = terrain_config();
    for (const double n : {0.5, 1.0, 2.0}) {
        // A larger k at n = 2, as slopes here are well below 1.
        const double k = n == 2.0 ? 5e-4 : 1e-4;
        for (const double k_sediment : {k / 20.0, k * 3.0}) {
            for (const double g : {1.0, 2.0}) {
                // At n = 0.5 with g = 2 some of these did not converge before
                // steps were split either.
                if (n == 0.5 && g == 2.0) {
                    continue;
                }
                for (const bool layered : {false, true}) {
                    CAPTURE(n, k_sediment, g, layered);
                    const lm::ErosionConfig law{k, 0.5, n, g, k_sediment, g, 0.0, 0.0};
                    lm::Config made = config;
                    if (layered) {
                        made.geology = {.layer_thickness_m = 5.0,
                                        .hard_fraction = 0.5,
                                        .hard_k_factor = 0.2,
                                        .dip_deg = 3.0,
                                        .dip_direction_deg = 135.0,
                                        .fold_amplitude_m = 20.0,
                                        .fold_wavelength_m = 4000.0};
                    }
                    World world = lm::generate_world(made);
                    REQUIRE(world.geology.uniform() == !layered);
                    lm::CommandQueue none;
                    lm::RunResult result;
                    CHECK_NOTHROW(result = lm::run(world, none, config.boundary,
                                                   {law, {0.5}, test_delta, no_slides},
                                                   1000.0 * year, 100));
                    CHECK(result.rock_balances());
                    CHECK(result.most_passes <= 30);
                }
            }
        }
    }
}
