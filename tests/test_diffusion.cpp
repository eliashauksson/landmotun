#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "core/config.hpp"
#include "core/hash.hpp"
#include "core/units.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/diffusion.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

namespace {

using lm::EdgeKind;
using lm::World;

// Fixed ends, and nothing across the long sides: a hill in one dimension.
const lm::BoundaryConfig ends_outlet{EdgeKind::outlet, EdgeKind::outlet, EdgeKind::closed,
                                     EdgeKind::closed};

// One diffusion of the ground, with the water of that ground.
lm::DiffusionReport diffuse(lm::Field2D<double>& z, const lm::BoundaryConfig& boundary,
                            double d_dt_m2) {
    const lm::DepressionFill fill = lm::fill_depressions(z, boundary);
    lm::RawVector<double> old;
    return lm::diffuse_hillslope(z, fill, d_dt_m2, old);
}

constexpr double base_m = 100.0;  // above sea level, so that low ground is not sea
constexpr double amplitude_m = 10.0;

// 100 + 10 sin(pi x / length) on a strip of cells + 1 columns, with x and length
// taken between the centres of the two outlet columns.
lm::Field2D<double> sine_hill(int cells, double length_m) {
    lm::Field2D<double> z(cells + 1, 3, length_m / cells);
    for (int j = 0; j < z.ny(); ++j) {
        for (int i = 0; i <= cells; ++i) {
            const bool end = i == 0 || i == cells;
            z(i, j) = base_m +
                      (end ? 0.0 : amplitude_m * std::sin(std::numbers::pi * i / cells));
        }
    }
    return z;
}

}  // namespace

TEST_CASE("diffusion substeps keep r at most 1/4", "[sim][diffusion]") {
    // dx = 100 m: r = 1/4 at D * dt = 2500 m^2.
    CHECK(lm::diffusion_substeps(0.0, 100.0) == 1);
    CHECK(lm::diffusion_substeps(1.0, 100.0) == 1);
    CHECK(lm::diffusion_substeps(2500.0, 100.0) == 1);
    CHECK(lm::diffusion_substeps(std::nextafter(2500.0, 1e300), 100.0) == 2);
    CHECK(lm::diffusion_substeps(10'000.0, 100.0) == 4);
    CHECK(lm::diffusion_substeps(2500.0 * lm::max_diffusion_substeps, 100.0) ==
          lm::max_diffusion_substeps);
    constexpr double inf = std::numeric_limits<double>::infinity();
    CHECK_THROWS_AS(lm::diffusion_substeps(2501.0 * lm::max_diffusion_substeps, 100.0),
                    std::invalid_argument);
    CHECK_THROWS_AS(lm::diffusion_substeps(-1.0, 100.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::diffusion_substeps(inf, 100.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::diffusion_substeps(1.0, 0.0), std::invalid_argument);
}

TEST_CASE("diffusion spreads a bump to its four neighbours and keeps its volume",
          "[sim][diffusion]") {
    lm::Field2D<double> z(10, 10, 100.0);
    z.fill(100.0);
    z(5, 5) = 108.0;
    // r = 1/8, so every height is exact. The bump is far from the outlet edge.
    const lm::DiffusionReport report = diffuse(z, west_outlet, 1250.0);
    CHECK(report.substeps == 1);
    CHECK(report.in_m3 == 0.0);
    CHECK(report.out_m3 == 0.0);
    CHECK(z(5, 5) == 104.0);
    CHECK(z(4, 5) == 101.0);
    CHECK(z(6, 5) == 101.0);
    CHECK(z(5, 4) == 101.0);
    CHECK(z(5, 6) == 101.0);
    CHECK(z(4, 4) == 100.0);
    double sum = 0.0;
    for (const double height : z.values()) {
        sum += height - 100.0;
    }
    CHECK(sum == 8.0);
}

TEST_CASE("nothing crosses a closed edge by diffusion", "[sim][diffusion]") {
    lm::Field2D<double> z(10, 10, 100.0);
    z.fill(100.0);
    z(9, 9) = 108.0;  // a corner of two closed edges
    const lm::DiffusionReport report = diffuse(z, west_outlet, 1250.0);
    CHECK(report.out_m3 == 0.0);
    CHECK(z(9, 9) == 106.0);
    CHECK(z(8, 9) == 101.0);
    CHECK(z(9, 8) == 101.0);
}

TEST_CASE("creep into a lake leaves, and the lake does not change", "[sim][diffusion]") {
    lm::Field2D<double> z(6, 5, 100.0);
    z.fill(10.0);
    z(2, 2) = 5.0;   // a lake up to 10 m
    z(3, 2) = 12.0;  // a cell on its shore
    const lm::DiffusionReport report = diffuse(z, west_outlet, 1250.0);
    // Measured against the water, not the lake bed: 1/8 * 2 m to each of four.
    CHECK(z(2, 2) == 5.0);
    CHECK(z(3, 2) == 11.0);
    CHECK(z(4, 2) == 10.25);
    CHECK(z(3, 1) == 10.25);
    CHECK(z(3, 3) == 10.25);
    CHECK(report.out_m3 == 0.25 * 1e4);
    CHECK(report.in_m3 == 0.0);
}

TEST_CASE("creep into the sea leaves, measured against sea level", "[sim][diffusion]") {
    lm::Field2D<double> z(6, 5, 100.0);
    z.fill(10.0);
    for (int j = 0; j < 5; ++j) {
        z(0, j) = -5.0;
    }
    const lm::DiffusionReport report = diffuse(z, west_outlet, 1250.0);
    for (int j = 0; j < 5; ++j) {
        CHECK(z(0, j) == -5.0);
        CHECK(z(1, j) == 8.75);
        CHECK(z(2, j) == 10.0);
    }
    CHECK(report.out_m3 == 5 * 1.25 * 1e4);
    CHECK(report.in_m3 == 0.0);
}

TEST_CASE("a dry outlet cell above its neighbour feeds the map", "[sim][diffusion]") {
    lm::Field2D<double> z(6, 5, 100.0);
    z.fill(10.0);
    for (int j = 0; j < 5; ++j) {
        z(0, j) = 20.0;  // the east outlet column, at 10 m, keeps the ground dry
    }
    const lm::DiffusionReport report = diffuse(z, ends_outlet, 1250.0);
    for (int j = 0; j < 5; ++j) {
        CHECK(z(0, j) == 20.0);
        CHECK(z(1, j) == 11.25);
    }
    CHECK(report.in_m3 == 5 * 1.25 * 1e4);
    CHECK(report.out_m3 == 0.0);
}

TEST_CASE("a sine hill decays by the factor of the discrete scheme", "[sim][diffusion]") {
    constexpr int cells = 40;
    lm::Field2D<double> z = sine_hill(cells, 4000.0);
    const double dx = z.dx();
    const double d_dt = 7.3 * dx * dx;
    const lm::DiffusionReport report = diffuse(z, ends_outlet, d_dt);
    REQUIRE(report.substeps == 30);
    const double r = d_dt / (dx * dx) / 30.0;
    const double half = std::sin(std::numbers::pi / (2.0 * cells));
    const double factor = std::pow(1.0 - 4.0 * r * half * half, 30);
    REQUIRE(factor < 0.96);
    for (int i = 0; i <= cells; ++i) {
        const double expected =
            base_m + factor * amplitude_m * std::sin(std::numbers::pi * i / cells);
        CHECK(std::abs(z(i, 1) - expected) < 1e-11);
    }
}

TEST_CASE("a sine hill's decay approaches the continuum rate as dx shrinks",
          "[sim][diffusion]") {
    constexpr double length_m = 4000.0;
    const double k = std::numbers::pi / length_m;
    const double d_dt = std::log(2.0) / (k * k);  // halves the hill
    std::vector<double> errors;
    for (const int cells : {10, 20, 40}) {
        lm::Field2D<double> z = sine_hill(cells, length_m);
        diffuse(z, ends_outlet, d_dt);
        errors.push_back(std::abs((z(cells / 2, 1) - base_m) - 0.5 * amplitude_m));
    }
    // Second order in dx, with r near 1/4 on all three.
    CHECK(errors[0] < 0.05);
    for (std::size_t n = 1; n < errors.size(); ++n) {
        const double ratio = errors[n - 1] / errors[n];
        CHECK(ratio > 3.5);
        CHECK(ratio < 4.5);
    }
}

TEST_CASE("a hill under uniform uplift becomes the steady parabola", "[sim][diffusion]") {
    constexpr int cells = 20;
    constexpr double dx = 100.0;
    constexpr double uplift = 0.001;  // m/yr
    constexpr double d = 1.0;         // m^2/yr
    constexpr double dt_yr = 2000.0;  // r = 0.2: one substep
    World world = flat_world(cells + 1, 3, base_m, dx);
    world.forcing.uplift_m_per_yr = uplift;

    // Steady: no height moved by more than 1e-12 m in the last step. The slowest
    // shape of the error then shrinks by about 1/200 a step, so what is left of
    // it is below 1e-9 m.
    std::vector<lm::Timing> timings;
    double moved = 1.0;
    int steps = 0;
    while (moved > 1e-12 && steps < 20'000) {
        const lm::Field2D<double> before = world.bedrock;
        const lm::StepReport report =
            lm::advance(world, ends_outlet, {no_erosion, {d}, test_delta, no_slides}, dt_yr * year,
                        timings);
        REQUIRE(report.substeps == 1);
        moved = 0.0;
        for (std::size_t c = 0; c < world.bedrock.size(); ++c) {
            moved = std::max(moved, std::abs(world.bedrock.values()[c] - before.values()[c]));
        }
        ++steps;
    }
    REQUIRE(moved <= 1e-12);

    // A step uplifts and then diffuses. With one substep the heights after
    // uplift are the exact parabola U x (L - x) / (2 D), so the stored ones lie
    // one rise below it: an error of first order in dt.
    const double length = cells * dx;
    const double rise = uplift * dt_yr;
    for (int j = 0; j < 3; ++j) {
        for (int i = 1; i < cells; ++i) {
            const double x = i * dx;
            const double parabola = base_m + uplift * x * (length - x) / (2.0 * d);
            CHECK(std::abs(world.bedrock(i, j) + rise - parabola) < 1e-9);
        }
        CHECK(world.bedrock(0, j) == base_m);
        CHECK(world.bedrock(cells, j) == base_m);
    }
}

TEST_CASE("a symmetric start stays symmetric bit for bit", "[sim][diffusion]") {
    // Diffusion alone, with the fill of each ground: its order of cells does not
    // matter. (A whole step with lakes is symmetric under transposition only: the
    // exit of a lake cell is the first cell of its receiver path, and the
    // routing's tie-breaks are not mirror-symmetric, so a lake's cells may fall
    // into different groups on the two sides. See GROUPS of sim/lakes.hpp.)
    constexpr int side = 33;
    World world = flat_world(side, side, 0.0);
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            // Distances to the nearer edge in x and y, in a fixed order.
            const int a = std::min(i, side - 1 - i);
            const int b = std::min(j, side - 1 - j);
            const double low = std::min(a, b);
            const double high = std::max(a, b);
            world.bedrock(i, j) =
                100.0 + 37.3 * std::sin(0.9 * low) * std::sin(0.9 * high) + 1.7 * (low + high);
        }
    }
    const lm::Field2D<double> start = world.bedrock;
    REQUIRE(lm::summarise_lakes(lm::fill_depressions(start, all_outlet)).cells > 0);
    const double d_dt_m2 = 0.7 * start.dx() * start.dx();  // several substeps
    lm::RawVector<double> space;
    for (int step = 0; step < 20; ++step) {
        const lm::DepressionFill fill = lm::fill_depressions(world.bedrock, all_outlet);
        const lm::DiffusionReport report =
            lm::diffuse_hillslope(world.bedrock, fill, d_dt_m2, space);
        REQUIRE(report.substeps > 1);
    }
    REQUIRE(lm::hash_field(world.bedrock) != lm::hash_field(start));
    int different = 0;
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            const double z = world.bedrock(i, j);
            different += z != world.bedrock(side - 1 - i, j) ? 1 : 0;
            different += z != world.bedrock(i, side - 1 - j) ? 1 : 0;
            different += z != world.bedrock(j, i) ? 1 : 0;
        }
    }
    CHECK(different == 0);
}

TEST_CASE("the rock ledger closes with diffusion alone, in and out", "[sim][diffusion]") {
    // A rough surface with a high dry outlet edge, a lake and a closed side.
    World world = flat_world(40, 30, 0.0);
    for (int j = 0; j < 30; ++j) {
        for (int i = 0; i < 40; ++i) {
            world.bedrock(i, j) = 500.0 + 80.0 * std::sin(0.7 * i) * std::cos(0.45 * j) + 3.0 * i;
        }
    }
    lm::CommandQueue commands;
    const lm::RunResult result =
        lm::run(world, commands, ends_outlet, {no_erosion, {2.0}, test_delta, no_slides},
                3000.0 * year, 200);
    CHECK(result.substeps == 3);
    CHECK(result.diffusion_in_m3.value() > 0.0);
    CHECK(result.diffusion_out_m3.value() > 0.0);
    CHECK(result.rock_balances());
    // Far below what the smallest of the two flows would leave if unrecorded.
    CHECK(result.rock_limit_m3 <
          1e-6 * std::min(result.diffusion_in_m3.value(), result.diffusion_out_m3.value()));
}

TEST_CASE("without diffusivity no diffusion runs", "[sim][diffusion]") {
    World world = flat_world(8, 6, 10.0);
    world.bedrock(4, 3) = 20.0;
    world.sediment.fill(1.0);
    const std::uint64_t before = lm::hash_field(world.bedrock);
    std::vector<lm::Timing> timings;
    const lm::StepReport report =
        lm::advance(world, all_outlet, {no_erosion, {0.0}, test_delta, no_slides}, year, timings);
    CHECK(report.substeps == 0);
    CHECK(lm::hash_field(world.bedrock) == before);
    for (const lm::Timing& timing : timings) {
        CHECK(timing.name != "diffusion");
    }
}

TEST_CASE("advance refuses diffusion it cannot do and leaves the world alone",
          "[sim][diffusion]") {
    constexpr double inf = std::numeric_limits<double>::infinity();
    World good = flat_world(8, 6, 10.0);
    good.bedrock(4, 3) = 20.0;
    good.forcing.uplift_m_per_yr = 0.001;
    const auto refused = [](World world, double diffusivity) {
        const std::uint64_t before = lm::hash_field(world.bedrock);
        std::vector<lm::Timing> timings;
        CHECK_THROWS_AS(
            lm::advance(world, all_outlet, {no_erosion, {diffusivity}, test_delta, no_slides},
                        1000.0 * year, timings),
            std::invalid_argument);
        CHECK(lm::hash_field(world.bedrock) == before);
        CHECK(world.time_s == 0.0);
    };
    refused(good, -1.0);
    refused(good, inf);
    refused(good, std::numeric_limits<double>::quiet_NaN());
    refused(good, 1e9);    // too many substeps
    refused(good, 1e308);  // D * dt overflows

    World world = good;
    world.sediment(1, 1) = -1.0;
    refused(world, 0.01);
    world = good;
    world.sediment(1, 1) = std::numeric_limits<double>::quiet_NaN();
    refused(world, 0.01);
    world = good;
    world.bedrock(4, 3) = 1e308;  // a difference of heights could overflow
    refused(world, 0.01);
}

TEST_CASE("diffuse_hillslope refuses a fill of another grid", "[sim][diffusion]") {
    lm::Field2D<double> z(8, 6, 100.0);
    lm::Field2D<double> other(6, 8, 100.0);
    const lm::DepressionFill fill = lm::fill_depressions(other, all_outlet);
    lm::RawVector<double> old;
    CHECK_THROWS_AS(lm::diffuse_hillslope(z, fill, 1.0, old), std::invalid_argument);
}

TEST_CASE("the edge that a step makes beforehand has room for every contact", "[sim][diffusion]") {
    // Lakes, sea, outlets and river cells, with two substeps.
    lm::World world = lm::generate_world(large_terrain_config());
    const lm::Field2D<double> start = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(start, all_outlet);
    std::vector<std::uint8_t> river(start.size(), 0);
    for (std::size_t c = 0; c < river.size(); c += 5) {
        river[c] = fill.holds_level(c) ? 0 : 1;
    }
    const double d_dt_m2 = 0.45 * start.dx() * start.dx();
    struct Crept {
        lm::Field2D<double> ground;
        std::vector<double> handed;
        lm::DiffusionReport report;
    };
    const auto creep = [&](lm::CreepEdge* edge) {
        Crept crept{start, std::vector<double>(river.size(), 0.0), {}};
        lm::RawVector<double> old;
        lm::HandOver over{river, crept.handed};
        crept.report = lm::diffuse_hillslope(crept.ground, fill, d_dt_m2, old, nullptr, nullptr,
                                             &over, edge);
        return crept;
    };
    lm::CreepEdge edge(fill, river);
    std::size_t room = 0;
    std::vector<const void*> places;
    for (const auto& part : edge.parts) {
        room += part.flux.capacity();
        places.push_back(part.flux.data());
    }
    // The contacts of free cells with fixed ones, counted from the fixed cells.
    std::size_t contacts = 0;
    const auto fixed = [&](int i, int j) {
        const std::size_t c = start.index(i, j);
        return fill.holds_level(c) || river[c] != 0;
    };
    for (int j = 0; j < start.ny(); ++j) {
        for (int i = 0; i < start.nx(); ++i) {
            if (fixed(i, j)) {
                contacts += i > 0 && !fixed(i - 1, j) ? 1 : 0;
                contacts += i + 1 < start.nx() && !fixed(i + 1, j) ? 1 : 0;
                contacts += j > 0 && !fixed(i, j - 1) ? 1 : 0;
                contacts += j + 1 < start.ny() && !fixed(i, j + 1) ? 1 : 0;
            }
        }
    }
    CHECK(room == contacts);

    const Crept with = creep(&edge);
    const Crept without = creep(nullptr);
    REQUIRE(with.report.substeps == 2);
    CHECK(std::ranges::equal(with.ground.values(), without.ground.values()));
    CHECK(with.handed == without.handed);
    CHECK(with.report.out_m3 == without.report.out_m3);
    CHECK(with.report.handed_m3 == without.report.handed_m3);
    CHECK(with.report.out_m3 > 0.0);
    CHECK(with.report.handed_m3 > 0.0);
    for (std::size_t p = 0; p < places.size(); ++p) {
        CHECK(edge.parts[p].flux.data() == places[p]);
    }

    CHECK(lm::CreepEdge(lm::DepressionFill{}, {}).parts.empty());
    edge.parts.pop_back();
    CHECK_THROWS_AS(creep(&edge), std::invalid_argument);
    CHECK_THROWS_AS(lm::CreepEdge(fill, std::vector<std::uint8_t>(3, 0)), std::invalid_argument);
}
