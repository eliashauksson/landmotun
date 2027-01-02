// The gravel that rivers keep on their bed (sim/gravel.hpp, S55). Its bits are checked
// against a second version by tools/python/check_step.py; here, that it solves its
// equations and what it must lead to.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "river_line.hpp"
#include "same_world.hpp"
#include "sim/channels.hpp"
#include "sim/commands.hpp"
#include "sim/gravel.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
using lm::World;

namespace {

constexpr double uplift = 0.001;  // m/yr

// Level layers of which the one that begins at the height 0 is hard if hard[0] says so,
// and the j-th below it if hard[j] does.
lm::Geology layers_like(const lm::Field2D<double>& grid, double thickness_m,
                        const std::vector<bool>& hard) {
    lm::Geology geology;
    geology.offset_m = lm::Field2D<double>(grid.nx(), grid.ny(), grid.dx());
    geology.layer_thickness_m = thickness_m;
    geology.hard_fraction = 0.5;
    geology.hard_k_factor = 0.5;
    const auto fits = [&] {
        for (std::size_t j = 0; j < hard.size(); ++j) {
            const double factor = lm::layer_k_factor(geology, -static_cast<std::int64_t>(j));
            if (lm::is_hard_rock(factor) != hard[j]) {
                return false;
            }
        }
        return true;
    };
    while (!fits()) {
        ++geology.salt;
    }
    return geology;
}

// With fans in lakes, creep and slides, on ground with rock layers.
lm::Processes all_with_gravel(double scale_m, double g = 1.0, double channel_area_m2 = 2e5) {
    lm::ErosionConfig erosion = with_channels(one_material(5e-5, 0.5, 1.0, g), channel_area_m2);
    erosion.k_sediment = 1e-4;
    erosion.gravel_scale_m = scale_m;
    return with_lake_fans(everything(erosion));
}

}  // namespace

TEST_CASE("the gravel cover solves SPACE's equations over the step", "[sim][gravel][analytic]") {
    // Hard, soft and hard rock under the bed: 0.3 m, 0.4 m, and more than any case cuts.
    const lm::Field2D<double> grid(1, 1, 100.0);
    const lm::Geology layers = layers_like(grid, 0.4, {true, false, true, true, true, true});
    int through_three = 0;
    int thickened = 0;
    int thinned = 0;
    for (const double n : {1.0, 2.0}) {
        for (const double sediment : {0.0, 0.2, 3.0}) {
            for (const double load : {0.5, 40.0, 120.0}) {
                CAPTURE(n, sediment, load);
                const double a = 0.05;
                const double risen = 4.0;
                lm::CoveredCell cell{.f = n == 1.0 ? 0.9 : 0.3, .n = n, .a = a, .load_m = load,
                                     .risen_m = risen, .top_m = risen + a * load / (1.0 + a),
                                     .sediment_m = sediment, .scale_m = 1.0, .rock_ratio = 0.8,
                                     .layers = &layers, .surface_layer = 0, .depth_m = 0.3};
                const lm::CoveredHeight first = lm::solve_covered(cell, 0.0);
                // From there, so that the solve's own tolerance does not show.
                const lm::CoveredHeight solved = lm::solve_covered(cell, first.height_m);
                REQUIRE(solved.converged);
                const double x = solved.height_m;
                CHECK(x == Approx(first.height_m).epsilon(1e-5));
                CHECK(x > 0.0);
                CHECK(x < cell.top_m);

                // Their Eqs. 5 and 6 in small steps, for the slope and the deposit found.
                const double e = cell.f * std::pow(x, n);
                const double deposit = a * (load + (risen - x));
                (deposit > e ? thickened : thinned) += 1;
                constexpr int steps = 100'000;
                double cover = sediment;
                double cut = 0.0;
                for (int i = 0; i < steps; ++i) {
                    const double open = std::exp(-cover / cell.scale_m);
                    const double ratio = cut < 0.3 ? 0.4 : cut < 0.7 ? 0.8 : 0.4;
                    cover += (deposit - e * (1.0 - open)) / steps;
                    cut += ratio * e * open / steps;
                }
                CHECK(solved.rock_cut_m == Approx(cut).margin(1e-4));
                // What the height and the cut leave of the sediment.
                CHECK(x - risen + sediment + solved.rock_cut_m == Approx(cover).margin(1e-4));
                through_three += cut > 0.7 ? 1 : 0;
            }
        }
    }
    CHECK(through_three > 0);
    CHECK(thickened > 0);
    CHECK(thinned > 0);
}

TEST_CASE("the gravel cover's solve ends where Newton's steps alone do not", "[sim][gravel]") {
    // Rock that does not wear. From some starts Newton's steps jump between 0.044 and
    // 0.776 m for ever; the root is the height that a solve from beside it finds.
    lm::CoveredCell cell{.f = 9.69647, .n = 2.0, .a = 0.376784, .load_m = 4.49676,
                         .risen_m = -0.000125, .top_m = 1.2305, .sediment_m = 0.0,
                         .scale_m = 0.0473658, .rock_ratio = 0.0};
    const lm::CoveredHeight beside = lm::solve_covered(cell, 0.36);
    REQUIRE(beside.converged);
    REQUIRE(beside.iterations < 5);
    for (const double start : {0.0, 0.05, 0.5, 1.0}) {
        CAPTURE(start);
        const lm::CoveredHeight found = lm::solve_covered(cell, start);
        CHECK(found.converged);
        CHECK(found.height_m == Approx(beside.height_m).epsilon(1e-3));
    }
    CHECK(lm::solve_covered(cell, 1.0).iterations > lm::gravel_newton_iterations);
    // Far beyond any world: the slope cancels to 0 on the way, and a step without end must
    // not count as the last one.
    cell = {.f = 35.586918469516853, .n = 4.0, .a = 0.48437807864963367,
            .load_m = 644061.04896989744, .risen_m = 10.445630403896123,
            .top_m = 210178.63520439077, .sediment_m = 0.0, .scale_m = 0.012660229209152576,
            .rock_ratio = 0.0};
    const lm::CoveredHeight far = lm::solve_covered(cell, 123382.05783822206);
    CHECK(std::isfinite(far.height_m));
    CHECK(std::isfinite(far.rock_cut_m));
}

TEST_CASE("a steady river has SPACE's slope and gravel, at any step and cell",
          "[sim][gravel][analytic]") {
    // Shobe et al. 2017, Eqs. 18 and 21, handed all its hillsides' uplift.
    constexpr double g = 1.0;
    for (const bool hard : {false, true}) {
        for (const double dx : {200.0, 100.0}) {
            for (const double n : {1.0, 2.0}) {
                for (const double dt_yr : {500.0, 5000.0}) {
                    CAPTURE(hard, dx, n, dt_yr);
                    Line line{.dx = dx, .n = n, .softer = 2.0, .gravel_scale_m = 1.0,
                              .dt_yr = dt_yr};
                    const double factor = hard ? 0.5 : 1.0;  // of the rock's k
                    if (hard) {
                        line.geology = layers_like(line.bedrock, 10.0, {true});
                        line.geology.hard_fraction = 1.0;  // every layer
                    }
                    line.run(g, uplift, line.hillsides(uplift));
                    REQUIRE(line.steady);
                    CHECK(line.most_passes < 12);
                    const double softer = line.softer / factor;  // k_sediment / the rock's k
                    double off_slope = 0.0;
                    double off_cover = 0.0;
                    for (std::size_t i = 1; i <= line.cells; ++i) {
                        const double power = line.softer * line.cut(i);
                        off_slope = std::max(
                            off_slope, std::abs(power / ((g + softer) * uplift) - 1.0));
                        off_cover = std::max(off_cover, std::abs(line.sediment.values()[i] -
                                                                 std::log(1.0 + g / softer)));
                    }
                    CHECK(off_slope < 1e-6);
                    CHECK(off_cover < 1e-6);
                }
            }
        }
    }
}

TEST_CASE("a river with next to no sediment has next to no gravel", "[sim][gravel][analytic]") {
    constexpr double g = 1e-3;
    Line line{.dx = 100.0, .n = 1.0, .softer = 2.0, .gravel_scale_m = 1.0};
    line.run(g, uplift, line.hillsides(uplift));
    REQUIRE(line.steady);
    for (std::size_t i = 1; i <= line.cells; ++i) {
        CHECK(line.sediment.values()[i] == Approx(5e-4).epsilon(1e-3));
        CHECK(line.cut(i) == Approx(uplift).epsilon(1e-3));  // bare rock's
    }
}

TEST_CASE("under thick sediment a step is that of a river without the cover",
          "[sim][gravel]") {
    for (const double n : {1.0, 2.0}) {
        CAPTURE(n);
        constexpr double g = 1.0;
        Line with{.dx = 100.0, .n = n, .softer = 2.0};
        with.run(g, uplift, with.hillsides(uplift));
        for (std::size_t i = 1; i <= with.cells; ++i) {
            with.bedrock.values()[i] -= 200.0;
            with.sediment.values()[i] += 200.0;
        }
        const lm::Field2D<double> bedrock = with.bedrock;
        Line without = with;
        with.gravel_scale_m = 1.0;
        // Twice the hillsides' uplift, so that it is not steady.
        with.step(1, g, uplift, with.hillsides(2.0 * uplift));
        without.step(1, g, uplift, without.hillsides(2.0 * uplift));
        double off = 0.0;
        double moved = 0.0;
        double cut = 0.0;
        for (std::size_t i = 1; i <= with.cells; ++i) {
            const double before = bedrock.values()[i] + 200.0 - Line::base;
            off = std::max(off, std::abs(with.height[i] - without.height[i]));
            moved = std::max(moved, std::abs(with.height[i] - before));
            cut = std::max(cut, std::abs(with.bedrock.values()[i] - bedrock.values()[i] - 1.0));
        }
        CHECK(off < 1e-6);
        CHECK(moved > 0.01);
        CHECK(cut == 0.0);  // the rock only rose, by 1 m
    }
}

TEST_CASE("a long step through a rock boundary under gravel ends where many short ones do",
          "[sim][gravel]") {
    constexpr double g = 1.0;
    for (const double n : {1.0, 2.0}) {
        for (const bool into_hard : {true, false}) {
            CAPTURE(n, into_hard);
            const double k = n == 1.0 ? 1e-4 : 3e-3;
            // Steady on the upper rock, as uniform rock of its k.
            const double upper = into_hard ? 1.0 : 0.5;
            Line line{.dx = 100.0, .n = n, .k = upper * k, .softer = 2.0 / upper,
                      .gravel_scale_m = 1.0};
            line.run(g, uplift, line.hillsides(uplift));
            REQUIRE(line.steady);
            // The boundary half a metre under the bed, where a step cuts about 1 m.
            line.k = k;
            line.softer = 2.0;
            line.geology = layers_like(line.bedrock, 100.0, {!into_hard, into_hard});
            for (std::size_t i = 0; i <= line.cells; ++i) {
                line.geology.offset_m.values()[i] = 0.5 - line.bedrock.values()[i];
            }
            Line many = line;
            line.step(1, g, uplift, line.hillsides(uplift));
            many.dt_yr = 1.0;
            many.step(1000, g, uplift, many.hillsides(uplift));
            double off = 0.0;
            double lowest = std::numeric_limits<double>::infinity();
            for (std::size_t i = 1; i <= line.cells; ++i) {
                off += std::abs(line.sediment.values()[i] - many.sediment.values()[i]);
                lowest = std::min(lowest, many.bedrock.values()[i] +
                                              many.geology.offset_m.values()[i]);
            }
            CHECK(lowest < -0.1);  // the river is through the boundary
            // What steps of 1000 yr are off by in the trial (out/s55, one river through
            // layers of 10 m against steps of 100 yr): the height of the line's upper end by
            // 1.9 % at most, the gravel by 0.05 m on average.
            CHECK(line.height.back() == Approx(many.height.back()).epsilon(0.019));
            CHECK(off / static_cast<double>(line.cells) < 0.05);
        }
    }
}

TEST_CASE("the rock ledger closes with gravel on river beds, at two cell sizes",
          "[sim][gravel]") {
    for (const double width_m : {12800.0, 3200.0}) {
        CAPTURE(width_m);
        lm::Config config = layered_config(20.0, 0.5);
        config.map.width_m = width_m;
        World world = lm::generate_world(config);
        World bare = world;
        const double dx = world.bedrock.dx();
        const double area = 5.0 * dx * dx;
        lm::CommandQueue none;
        const auto run = [&](World& of, double scale_m) {
            return lm::run(of, none, config.boundary, all_with_gravel(scale_m, 1.0, area),
                           700.0 * year, 40);
        };
        run(bare, 0.0);
        const lm::RunResult result = run(world, 1.0);
        CAPTURE(result.rock.residual(), result.rock_limit_m3);
        CHECK(result.rock_balances());
        CHECK(result.rock_limit_m3 < 1e-9 * result.eroded_m3.value());
        CHECK(result.unconverged_cells == 0);
        CHECK(result.lake_river_m3.value() > 0.0);
        CHECK(result.handed_creep_m3.value() > 0.0);
        CHECK(result.handed_debris_m3.value() > 0.0);
        for (const double sediment : world.sediment.values()) {
            REQUIRE(sediment >= 0.0);
        }
        // One more step leaves gravel in each cell that was a river's in it (others may be
        // rivers' on the ground it leaves), and without the cover it does not.
        const auto bare_rivers = [&](World& of, double scale_m) {
            std::vector<lm::Timing> timings;
            const lm::GroundWater water =
                lm::ground_water(of.elevation(), config.boundary, 0.0, 1.0, timings);
            const std::vector<std::uint8_t> river =
                lm::find_river_cells(water.fill, water.drainage.area_m2, area).river;
            lm::advance(of, config.boundary, all_with_gravel(scale_m, 1.0, area), 700.0 * year,
                        timings);
            int count = 0;
            for (std::size_t c = 0; c < river.size(); ++c) {
                count += river[c] != 0 && of.sediment.values()[c] == 0.0 ? 1 : 0;
            }
            return count;
        };
        CHECK(bare_rivers(world, 1.0) == 0);
        CHECK(bare_rivers(bare, 0.0) > 100);
    }
}

TEST_CASE("with gravel, a run saved and continued gives the same world as one run",
          "[sim][gravel]") {
    const lm::Config config = layered_config(20.0, 0.5);
    const lm::Processes processes = all_with_gravel(1.0);
    World whole = lm::generate_world(config);
    World first = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, processes, 700.0 * year, 12);
    lm::run(first, none, config.boundary, processes, 700.0 * year, 5);
    World second = save_and_load(first, "gravel_split.lmsnap");
    lm::run(second, none, config.boundary, processes, 700.0 * year, 7);
    check_same(second, whole);
}

TEST_CASE("a long step with gravel on thin rock layers settles", "[sim][gravel]") {
    const lm::Config config = layered_config(0.5, 0.5);
    World world = lm::generate_world(config);
    lm::CommandQueue none;
    const lm::RunResult result =
        lm::run(world, none, config.boundary, all_with_gravel(1.0), 20'000.0 * year, 5);
    CHECK(result.rock_balances());
    CHECK(result.unconverged_cells == 0);
    CHECK(result.most_passes < 20);
}

TEST_CASE("a step with gravel that is refused changes nothing", "[sim][gravel]") {
    const lm::Config config = layered_config(20.0, 0.5);
    World world = lm::generate_world(config);
    world.sediment.fill(0.5);
    const World before = world;
    const auto step = [&](const lm::ErosionConfig& erosion, double years) {
        lm::Processes processes = all_with_gravel(1.0);
        processes.erosion = erosion;
        std::vector<lm::Timing> timings;
        lm::advance(world, config.boundary, processes, years * year, timings);
    };
    const lm::ErosionConfig good = all_with_gravel(1.0).erosion;
    lm::ErosionConfig harder = all_with_gravel(0.1, 10.0).erosion;
    harder.k = 1e-3;
    harder.k_sediment = 1e-6;  // far harder than the rock: the passes do not settle
    CHECK_THROWS_WITH(step(harder, 1'000'000.0),
                      Catch::Matchers::ContainsSubstring("did not converge in 100 passes"));
    check_same(world, before);
    for (const double scale_m : {-1.0, 101.0, std::numeric_limits<double>::infinity(),
                                 std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(scale_m);
        lm::ErosionConfig bad = good;
        bad.gravel_scale_m = scale_m;
        CHECK_THROWS_AS(step(bad, 100.0), std::invalid_argument);
    }
    lm::ErosionConfig bad = good;
    bad.k_sediment = 0.0;
    CHECK_THROWS_AS(step(bad, 100.0), std::invalid_argument);
    check_same(world, before);
    bad.g = 0.0;  // no deposition: no cover either, so nothing is wrong
    bad.g_sediment = 0.0;
    CHECK_NOTHROW(step(bad, 100.0));
    world = before;
    CHECK_NOTHROW(step(good, 100.0));
}

TEST_CASE("a law with a gravel cover that lacks what it needs is refused before anything changes",
          "[sim][gravel]") {
    const lm::Field2D<double> ground = profile_world({0.5, 20.0, 40.0, 60.0}).elevation();
    std::vector<lm::Timing> timings;
    const lm::GroundWater water = lm::ground_water(ground, west_outlet, 0.0, 1.0, timings);
    const std::vector<std::uint8_t> river(ground.size(), 1);
    const std::vector<double> handed(ground.size(), 0.1);
    std::vector<double> cut(ground.size(), -1.0);
    lm::Field2D<double> surface = ground;
    const auto erode = [&](const lm::ErosionLaw& law) {
        const lm::Field2D<double> bare(ground.nx(), ground.ny(), ground.dx());
        lm::Field2D<double> risen = ground;
        risen.values()[5] += 1.0;
        lm::RawVector<double> q_in;
        lm::LakeGroups no_lakes;
        lm::erode_and_deposit(surface, risen, bare, water.fill, water.routing,
                              water.drainage.area_m2, water.drainage.upstream_cells, law, q_in,
                              no_lakes, river);
    };
    const lm::ErosionLaw good{.k_dt = 0.1, .m = 0.5, .g = 1.0, .k_dt_sediment = 0.2,
                              .g_sediment = 1.0, .handed = handed, .gravel_scale_m = 1.0,
                              .rock_cut = cut};
    const auto refuses = [&](auto change) {
        lm::ErosionLaw law = good;
        change(law);
        CHECK_THROWS_AS(erode(law), std::invalid_argument);
    };
    refuses([](lm::ErosionLaw& law) { law.gravel_scale_m = -0.1; });
    refuses([](lm::ErosionLaw& law) { law.gravel_scale_m = 100.1; });
    refuses([](lm::ErosionLaw& law) {
        law.gravel_scale_m = std::numeric_limits<double>::quiet_NaN();
    });
    refuses([](lm::ErosionLaw& law) { law.handed = {}; });
    refuses([](lm::ErosionLaw& law) { law.g = law.g_sediment = 0.0; });
    refuses([](lm::ErosionLaw& law) { law.k_dt_sediment = 0.0; });
    refuses([](lm::ErosionLaw& law) { law.rock_cut = law.rock_cut.first(3); });
    CHECK(std::ranges::equal(surface.values(), ground.values()));
    erode(good);
    CHECK_FALSE(std::ranges::equal(surface.values(), ground.values()));
    CHECK(std::ranges::max(cut) > 0.0);
}

TEST_CASE("a step with gravel is the same under the 8 symmetries of the grid",
          "[sim][gravel]") {
    const World ground = island(32);
    const lm::Processes processes = all_with_gravel(1.0, 1.0, 30'000.0);
    const auto step = [&](World& world) {
        std::vector<lm::Timing> timings;
        return lm::advance(world, all_outlet, processes, 1000.0 * year, timings);
    };
    World done = ground;
    const lm::StepReport report = step(done);
    CHECK(report.river_cells > 100);
    CHECK(report.passes > 1);
    for (int symmetry = 1; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        World other = turned_world(ground, symmetry);
        step(other);
        const World expected = turned_world(done, symmetry);
        // Not bit for bit: FLUX adds a cell's donors by their index.
        CHECK(largest_difference(other.bedrock, expected.bedrock) < 1e-9);
        CHECK(largest_difference(other.sediment, expected.sediment) < 1e-9);
    }
}

TEST_CASE("a gravel scale below the least, or in a step without the load, does nothing",
          "[sim][gravel]") {
    const lm::Config config = layered_config(20.0, 0.5);
    const World start = lm::generate_world(config);
    const auto ran = [&](double scale_m, double g, double channel_area_m2) {
        World world = start;
        lm::CommandQueue none;
        lm::run(world, none, config.boundary, all_with_gravel(scale_m, g, channel_area_m2),
                700.0 * year, 10);
        return world;
    };
    const World off = ran(0.0, 1.0, 2e5);
    check_same(ran(0.005, 1.0, 2e5), off);
    check_same(ran(1.0, 0.0, 2e5), ran(0.0, 0.0, 2e5));  // g = 0
    check_same(ran(1.0, 1.0, 0.0), ran(0.0, 1.0, 0.0));  // no river cells
    CHECK(lm::world_difference(ran(0.01, 1.0, 2e5), off).has_value());
}
