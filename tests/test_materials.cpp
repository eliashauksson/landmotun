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

TEST_CASE("a cell takes its k from the sediment it starts the step with", "[sim][materials]") {
    // One step, m = 0, dt = 1 year, ground 100, 110: F = k / dx, and the cell ends
    // at (110 + F * 100) / (1 + F). Bedrock F = 1, sediment F = 3.
    const lm::ErosionConfig softer{100.0, 0.0, 1.0, 0.0, 300.0, 0.0};
    const auto after = [&](double cover, const lm::ErosionConfig& erosion) {
        World world = channel({100, 110}, {0, cover}, 100.0);
        step_once(world, west_outlet, erosion);
        return world;
    };
    CHECK(ground_at(after(0.0, softer), 1) == 105.0);  // bare: bedrock's F
    CHECK(ground_at(after(1.0, softer), 1) == 102.5);  // full cover: sediment's
    CHECK(ground_at(after(8.0, softer), 1) == 102.5);  // and no more beyond it
    CHECK(ground_at(after(0.5, softer), 1) == Approx(100.0 + 10.0 / 3.0).epsilon(1e-14));  // F = 2
    // Sediment takes the change first, then bedrock.
    const World thin = after(1.0, softer);  // ground fell 7.5 m through 1 m of cover
    CHECK(thin.sediment(1, 1) == 0.0);
    CHECK(thin.bedrock(1, 1) == 102.5);
    const World thick = after(8.0, softer);
    CHECK(thick.sediment(1, 1) == 0.5);
    CHECK(thick.bedrock(1, 1) == 102.0);

    // Sediment the harder: bare rock still has bedrock's k.
    const lm::ErosionConfig harder{300.0, 0.0, 1.0, 0.0, 100.0, 0.0};
    CHECK(ground_at(after(0.0, harder), 1) == 102.5);
    CHECK(ground_at(after(1.0, harder), 1) == 105.0);
}

TEST_CASE("at n = 2 too, each cover has its own k", "[sim][materials]") {
    // x + G x^2 = 10 with G = k / dx^2: G = 0.2 gives x = 5, G = 0.6 gives 10 / 3.
    const lm::ErosionConfig erosion{2000.0, 0.0, 2.0, 0.0, 6000.0, 0.0};
    for (const auto& [cover, height] :
         {std::pair{0.0, 105.0}, std::pair{4.0, 100.0 + 10.0 / 3.0}}) {
        World world = channel({100, 110}, {0, cover}, 100.0);
        step_once(world, west_outlet, erosion);
        CHECK(ground_at(world, 1) == Approx(height).epsilon(1e-12));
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
                    const lm::ErosionConfig erosion{k, 0.5, n, 0.5, ratio * k, 1.0};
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
    const lm::ErosionConfig softer{1e-4, 0.5, 1.0, 1.0, 3e-4, 0.25};
    const lm::ErosionConfig harder{1e-4, 0.5, 1.0, 0.5, 3e-5, 1.0};
    for (const lm::ErosionConfig& erosion : {softer, harder}) {
        CAPTURE(erosion.k_sediment);
        const lm::HillslopeConfig creep{0.5};
        World whole = lm::generate_world(config);
        World first = whole;
        lm::CommandQueue none;
        const lm::RunResult result =
            lm::run(whole, none, config.boundary, erosion, creep, test_delta, no_slides,
                    700.0 * year, 30);
        CAPTURE(result.rock.residual(), result.rock_limit_m3, result.most_passes);
        CHECK(result.rock_balances());
        CHECK(result.most_passes > 1);
        CHECK(result.deposited_cells > 100);
        CHECK(std::ranges::all_of(whole.sediment.values(), [](double s) { return s >= 0.0; }));
        // The materials differ, so the result is not that of one material.
        World one = first;
        lm::run(one, none, config.boundary,
                one_material(erosion.k, erosion.m, erosion.n,
                             erosion.g), creep, test_delta, no_slides,
                700.0 * year, 30);
        CHECK_FALSE(std::ranges::equal(one.bedrock.values(), whole.bedrock.values()));

        lm::run(first, none, config.boundary, erosion, creep, test_delta, no_slides, 700.0 * year,
                13);
        World second = save_and_load(first, "materials_split.lmsnap");
        lm::run(second, none, config.boundary, erosion, creep, test_delta, no_slides, 700.0 * year,
                17);
        check_same(second, whole);
    }
}

TEST_CASE("erosion runs on sediment alone when bedrock's k is 0", "[sim][materials]") {
    const lm::ErosionConfig only_sediment{0.0, 0.0, 1.0, 0.0, 100.0, 0.0};
    World world = channel({100, 110, 120}, {0, 0, 5}, 100.0);
    step_once(world, west_outlet, only_sediment);
    CHECK(ground_at(world, 1) == 110.0);  // bare rock holds
    CHECK(ground_at(world, 2) == 115.0);  // the cover is cut
}
