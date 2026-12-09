// Slope collapse (sim/landslides.hpp). Its bits are checked against a second
// version by tools/python/check_step.py; here, what the result must be like.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

#include "same_world.hpp"
#include "sim/depressions.hpp"
#include "sim/landslides.hpp"
#include "test_worlds.hpp"

namespace {

// The same values, none of them NaN or -0.0 here, so also the same bits.
bool same(const lm::Field2D<double>& a, const lm::Field2D<double>& b) {
    return std::ranges::equal(a.values(), b.values());
}

// Collapses with the water of the ground as it is, all edges outlets.
lm::LandslideReport collapse(lm::World& ground, const lm::LandslideConfig& slopes,
                             const std::vector<double>& k_factor = {}) {
    const lm::DepressionFill fill = lm::fill_depressions(ground.elevation(), all_outlet);
    lm::LandslideSpace space(ground.bedrock.size());
    return lm::collapse_slopes(ground.bedrock, ground.sediment, fill, slopes, k_factor, space);
}

double total(const lm::Field2D<double>& z) {
    double sum = 0.0;
    for (const double v : z.values()) {
        sum += v;
    }
    return sum;
}

// A column of sediment, `height` over every cell within `radius` of the middle.
lm::World column(int cells, double dx, double radius, double height) {
    lm::World ground = flat_world(cells, cells, 100.0, dx);
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            const double x = (i - 0.5 * (cells - 1)) * dx;
            const double y = (j - 0.5 * (cells - 1)) * dx;
            if (std::hypot(x, y) <= radius) {
                ground.sediment(i, j) = height;
            }
        }
    }
    return ground;
}

// Rough bedrock with patches of sediment, and a rock factor per cell.
lm::World rough(int cells, std::vector<double>& k_factor) {
    std::mt19937 random(11);  // the same numbers everywhere
    const auto unit = [&] { return static_cast<double>(random()) / 4294967296.0; };
    lm::World ground = flat_world(cells, cells, 100.0);
    k_factor.assign(ground.bedrock.size(), 1.0);
    for (std::size_t c = 0; c < ground.bedrock.size(); ++c) {
        ground.bedrock.values()[c] += 300.0 * unit();
        ground.sediment.values()[c] = unit() < 0.3 ? 50.0 * unit() : 0.0;
        if (unit() < 0.4) {
            k_factor[c] = 0.2;  // hard
        }
    }
    return ground;
}

// The cell that (i, j) goes to under one of the 8 symmetries of a square grid.
std::size_t turned(int i, int j, int cells, int symmetry) {
    if ((symmetry & 1) != 0) {
        i = cells - 1 - i;
    }
    if ((symmetry & 2) != 0) {
        j = cells - 1 - j;
    }
    if ((symmetry & 4) != 0) {
        std::swap(i, j);
    }
    return static_cast<std::size_t>(j * cells + i);
}

}  // namespace

TEST_CASE("slopes within their limits are left bit for bit", "[sim][landslides]") {
    // Planes at 0.4 along the axes and 0.57 across the diagonal, limit 0.6.
    lm::World ground = flat_world(20, 20, 100.0);
    for (int j = 0; j < 20; ++j) {
        for (int i = 0; i < 20; ++i) {
            ground.bedrock(i, j) += 40.0 * i + 40.0 * j;
            ground.sediment(i, j) = (i + j) % 2 == 0 ? 0.1 : 0.0;
        }
    }
    const lm::World before = ground;
    const lm::LandslideReport report = collapse(ground, {0.6, 0.8, 1.5});
    CHECK(report.sweeps == 0);
    CHECK(report.cut_cells == 0);
    CHECK(report.cut_m3 == 0.0);
    CHECK(same(ground.bedrock, before.bedrock));
    CHECK(same(ground.sediment, before.sediment));
}

TEST_CASE("after a collapse no cell is over its limit, and the volume is kept",
          "[sim][landslides]") {
    std::vector<double> k_factor;
    lm::World ground = rough(48, k_factor);
    const lm::LandslideConfig slopes{0.3, 0.5, 1.0};
    const lm::Field2D<double> start = ground.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(start, all_outlet);
    const double bedrock_before = total(ground.bedrock);
    lm::LandslideSpace space(start.size());
    const std::size_t queue_room = space.queue.capacity();
    const lm::LandslideReport report = lm::collapse_slopes(ground.bedrock, ground.sediment, fill,
                                                           slopes, k_factor, space);
    // Nothing was allocated during the stage.
    CHECK(space.queue.capacity() == queue_room);
    CHECK(space.lowered.capacity() == start.size());
    CHECK(report.cut_cells > 100);
    CHECK(report.sweeps > 0);
    CHECK(report.left_over_m == 0.0);
    CHECK(total(ground.bedrock) < bedrock_before);  // rock was cut

    // F of landslides.hpp, written again, on the ground as it now is.
    const lm::Field2D<double> z = ground.elevation();
    const auto value = [&](int i, int j) {
        return fill.holds_level(static_cast<std::size_t>(j * 48 + i)) ? fill.filled(i, j)
                                                                      : z(i, j);
    };
    double worst = 0.0;
    for (int j = 0; j < 48; ++j) {
        for (int i = 0; i < 48; ++i) {
            const auto c = static_cast<std::size_t>(j * 48 + i);
            if (fill.holds_level(c)) {
                continue;
            }
            const double rock = k_factor[c] < 1.0 ? 1.0 : 0.5;
            double ts = 1e300;
            double tr = 1e300;
            for (int dj = -1; dj <= 1; ++dj) {
                for (int di = -1; di <= 1; ++di) {
                    if ((di != 0 || dj != 0) && i + di >= 0 && i + di < 48 && j + dj >= 0 &&
                        j + dj < 48) {
                        const double d = di != 0 && dj != 0 ? 100.0 * std::sqrt(2.0) : 100.0;
                        ts = std::min(ts, value(i + di, j + dj) + slopes.sediment_slope * d);
                        tr = std::min(tr, value(i + di, j + dj) + rock * d);
                    }
                }
            }
            worst = std::max(worst, z(i, j) - std::max(ts, std::min(ground.bedrock(i, j), tr)));
            REQUIRE(ground.sediment(i, j) >= 0.0);
        }
    }
    CHECK(worst <= lm::landslide_tolerance_m);

    // What left the map is what the layers lost; fixed cells keep their ground.
    constexpr double dx2 = 100.0 * 100.0;
    CHECK(report.out_m3 > 0.0);
    CHECK(report.lake_m3 == 0.0);  // no lakes were handed in
    const double lost_m3 = (total(start) - total(z)) * dx2;
    CHECK(std::abs(lost_m3 - report.out_m3) <= report.rounding_m3 + 1e-9 * report.out_m3);
    CHECK(std::abs(report.cut_m3 - report.deposited_m3 - report.out_m3) <= 1e-9 * report.cut_m3);
}

TEST_CASE("a collapse turns and mirrors with its ground, bit for bit", "[sim][landslides]") {
    constexpr int cells = 31;
    std::vector<double> factor;
    const lm::World ground = rough(cells, factor);
    const lm::LandslideConfig slopes{0.3, 0.5, 1.0};
    lm::World done = ground;
    const lm::LandslideReport report = collapse(done, slopes, factor);
    CHECK(report.sweeps > 0);
    for (int symmetry = 1; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        lm::World other = ground;
        std::vector<double> other_factor = factor;
        lm::World expected = done;
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                const auto from = static_cast<std::size_t>(j * cells + i);
                const std::size_t to = turned(i, j, cells, symmetry);
                other.bedrock.values()[to] = ground.bedrock.values()[from];
                other.sediment.values()[to] = ground.sediment.values()[from];
                other_factor[to] = factor[from];
                expected.bedrock.values()[to] = done.bedrock.values()[from];
                expected.sediment.values()[to] = done.sediment.values()[from];
            }
        }
        collapse(other, slopes, other_factor);
        CHECK(same(other.bedrock, expected.bedrock));
        CHECK(same(other.sediment, expected.sediment));
    }
}

TEST_CASE("a collapsing column ends as a round cone, at two cell sizes", "[sim][landslides]") {
    constexpr double slope = 0.5;
    for (const double dx : {100.0, 50.0}) {
        CAPTURE(dx);
        const int cells = static_cast<int>(4000.0 / dx) + 1;
        lm::World ground = column(cells, dx, 350.0, 2000.0);
        const double volume = total(ground.sediment) * dx * dx;
        // The cone of that volume and slope.
        const double radius = std::cbrt(3.0 * volume / (std::numbers::pi * slope));
        const double height = slope * radius;
        const lm::LandslideReport report = collapse(ground, {slope, slope, slope});
        CHECK(report.left_over_m == 0.0);
        CHECK(report.out_m3 == 0.0);
        CHECK(std::abs(total(ground.sediment) * dx * dx - volume) <= 1e-9 * volume);

        // The summit within 3 % of the cone's, and the contours at a quarter,
        // half and three quarters of it within 10 % of circles of the cone's
        // radius there (8 neighbours make octagons).
        double summit = 0.0;
        for (const double h : ground.sediment.values()) {
            summit = std::max(summit, h);
        }
        CHECK(std::abs(summit - height) <= 0.03 * height);
        for (const double level : {0.25, 0.5, 0.75}) {
            CAPTURE(level);
            double above = 0.0;  // the farthest cell above the contour
            double below = 1e300;  // the nearest cell below it
            for (int j = 0; j < cells; ++j) {
                for (int i = 0; i < cells; ++i) {
                    const double r = std::hypot((i - 0.5 * (cells - 1)) * dx,
                                                (j - 0.5 * (cells - 1)) * dx);
                    if (ground.sediment(i, j) > level * height) {
                        above = std::max(above, r);
                    } else {
                        below = std::min(below, r);
                    }
                }
            }
            const double circle = (1.0 - level) * radius;
            CAPTURE(above, below, circle);
            CHECK(std::abs(above - circle) <= 0.1 * circle + dx);
            CHECK(std::abs(below - circle) <= 0.1 * circle + dx);
        }
    }
}

TEST_CASE("hard rock stands steeper than soft rock, and soft rock than sediment",
          "[sim][landslides]") {
    // A step 600 m high along i, of one material, with a rock floor.
    const auto face = [](bool sediment, double factor) {
        lm::World ground = flat_world(40, 40, 100.0);
        for (int j = 0; j < 40; ++j) {
            for (int i = 0; i < 20; ++i) {
                (sediment ? ground.sediment : ground.bedrock)(i, j) += 600.0;
            }
        }
        collapse(ground, {0.4, 0.8, 1.6}, std::vector<double>(ground.bedrock.size(), factor));
        double steepest = 0.0;
        const lm::Field2D<double> z = ground.elevation();
        for (int i = 1; i < 38; ++i) {
            steepest = std::max(steepest, (z(i, 20) - z(i + 1, 20)) / 100.0);
        }
        return steepest;
    };
    const double of_sediment = face(true, 1.0);
    const double soft = face(false, 1.0);
    const double hard = face(false, 0.2);
    CAPTURE(of_sediment, soft, hard);
    CHECK(of_sediment <= 0.4 + 1e-4);
    CHECK(of_sediment > 0.3);
    CHECK(soft <= 0.8 + 1e-4);
    CHECK(soft > 0.6);
    CHECK(hard <= 1.6 + 1e-4);
    CHECK(hard > 1.4);
}

TEST_CASE("landslides: wrong inputs are refused before anything changes", "[sim][landslides]") {
    lm::World ground = column(9, 100.0, 150.0, 500.0);
    const lm::World before = ground;
    const lm::DepressionFill fill = lm::fill_depressions(ground.elevation(), all_outlet);
    lm::LandslideSpace small(10);
    CHECK_THROWS_AS(lm::collapse_slopes(ground.bedrock, ground.sediment, fill, {0.6, 0.8, 1.5}, {},
                                        small),
                    std::invalid_argument);
    CHECK(same(ground.sediment, before.sediment));

    lm::World world = flat_world(9, 9, 100.0);
    std::vector<lm::Timing> timings;
    for (const double bad : {-1.0, 101.0, std::nan("")}) {
        CHECK_THROWS_AS(lm::advance(world, all_outlet,
                                    {no_erosion, {0.0}, {0.001, 0.05}, {0.5, bad, 1.0}}, year,
                                    timings),
                        std::invalid_argument);
    }
    CHECK(world.time_s == 0.0);
}

TEST_CASE("a run with landslides split in two matches one in one piece", "[sim][landslides]") {
    const lm::Config config = terrain_config();
    const lm::World start = lm::generate_world(config);
    const auto run = [&](lm::World& world, int steps) {
        lm::CommandQueue commands;
        return lm::run(world, commands, config.boundary,
                       {one_material(1e-5, 0.5, 1.0), {0.01}, {0.001, 0.05}, {0.05, 0.1, 0.2}},
                       1000.0 * year, steps);
    };
    lm::World whole = start;
    CHECK(run(whole, 6).slid_cells > 0);
    lm::World split = start;
    run(split, 3);
    run(split, 3);
    check_same(split, whole);
}
