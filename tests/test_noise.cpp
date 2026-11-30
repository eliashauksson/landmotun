#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "core/rng.hpp"
#include "sim/noise.hpp"

using lm::gradient_noise2;
using lm::gradient_noise2_m;

namespace {

struct Point {
    double x;
    double y;
};

// Deterministic points in [-half_width, half_width)^2, lattice units.
std::vector<Point> random_points(int count, double half_width, std::uint64_t seed) {
    lm::Xoshiro256ss rng(seed);
    std::vector<Point> points;
    points.reserve(static_cast<std::size_t>(count));
    for (int k = 0; k < count; ++k) {
        const double x = (2.0 * rng.uniform01() - 1.0) * half_width;
        const double y = (2.0 * rng.uniform01() - 1.0) * half_width;
        points.push_back({x, y});
    }
    return points;
}

}  // namespace

// Expected values come from a separate Python implementation written from the
// definition in noise.hpp (2026-11-30), not from this code. They pin the frozen
// definition: if one of these fails, all generated terrain has changed.
TEST_CASE("noise hash and values match the frozen definition", "[noise]") {
    CHECK(lm::noise_lattice_hash(0, 0, 0) == 0x238275bc38fcbe91ULL);
    CHECK(lm::noise_lattice_hash(1, 2, 3) == 0xb0f663006a112a38ULL);
    CHECK(lm::noise_lattice_hash(2, 1, 3) == 0xd62a7f6e291fef64ULL);
    CHECK(lm::noise_lattice_hash(-1, -1, 42) == 0x01a7881ce1e7bc36ULL);
    CHECK(lm::noise_lattice_hash(-1000000, 7, 0xffffffffffffffffULL) == 0xae65220ba6d3a7b5ULL);

    CHECK(gradient_noise2(0.5, 0.5, 1) == -0x1.befc251233f06p-4);
    CHECK(gradient_noise2(0.25, 0.75, 1) == -0x1.2a65267933ccbp-2);
    CHECK(gradient_noise2(3.1, -2.7, 42) == -0x1.0b0b83caa4069p-3);
    CHECK(gradient_noise2(-17.625, -0.375, 42) == 0x1.e4135b10d6940p-5);
    CHECK(gradient_noise2(1234.5678, -9876.54321, 2026) == 0x1.6f0b361801e55p-3);
    CHECK(gradient_noise2(-0.001, 100000.999, 0) == 0x1.1bbdacdde2600p-11);
}

TEST_CASE("noise: same seed gives the same output in any order", "[noise]") {
    const auto points = random_points(1000, 100.0, 11);
    std::vector<double> first;
    for (const auto& p : points) {
        first.push_back(gradient_noise2(p.x, p.y, 5));
    }
    for (std::size_t k = points.size(); k-- > 0;) {
        REQUIRE(gradient_noise2(points[k].x, points[k].y, 5) == first[k]);
    }
}

TEST_CASE("noise is zero at lattice points, including negative ones", "[noise]") {
    for (const std::uint64_t seed : {0ULL, 1ULL, 42ULL, 0xffffffffffffffffULL}) {
        for (int iy = -20; iy <= 20; ++iy) {
            for (int ix = -20; ix <= 20; ++ix) {
                REQUIRE(gradient_noise2(ix, iy, seed) == 0.0);
            }
        }
        REQUIRE(gradient_noise2(-1000003.0, 999999.0, seed) == 0.0);
    }
}

TEST_CASE("noise stays within its bounds", "[noise]") {
    constexpr double proven = std::numbers::sqrt2;
    constexpr double tight = std::numbers::sqrt2 / 2.0 + 1e-12;
    double largest = 0.0;
    for (const std::uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL}) {
        for (const auto& p : random_points(50000, 500.0, seed + 100)) {
            largest = std::max(largest, std::fabs(gradient_noise2(p.x, p.y, seed)));
        }
    }
    CHECK(largest <= proven);
    CHECK(largest <= tight);
    // Not vacuous: the noise has real amplitude.
    CHECK(largest > 0.5);
}

// |n| <= sum of weight * |offset| over the four corners, whatever unit
// gradients the hash picks. Checking that expression on a fine grid over one
// cell supports the sqrt(2)/2 bound independently of random sampling.
TEST_CASE("noise: worst case over all unit gradients is sqrt(2)/2", "[noise]") {
    const auto fade = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
    constexpr int steps = 1000;
    double largest = 0.0;
    for (int j = 0; j <= steps; ++j) {
        const double fy = static_cast<double>(j) / steps;
        for (int i = 0; i <= steps; ++i) {
            const double fx = static_cast<double>(i) / steps;
            const double u = fade(fx);
            const double v = fade(fy);
            const double envelope = (1 - u) * (1 - v) * std::hypot(fx, fy) +
                                    u * (1 - v) * std::hypot(fx - 1, fy) +
                                    (1 - u) * v * std::hypot(fx, fy - 1) +
                                    u * v * std::hypot(fx - 1, fy - 1);
            largest = std::max(largest, envelope);
        }
    }
    CHECK(largest <= std::numbers::sqrt2 / 2.0 + 1e-12);
    CHECK(largest >= std::numbers::sqrt2 / 2.0 - 1e-12);
}

// Along x: dn/dx = (blend of gradient x components) + fade'(fx) * (difference
// of corner values). The first term is at most 1. fade' is at most 15/8, and
// the difference is at most 2*sqrt(2). So |dn/dx| <= 1 + (15/8)*2*sqrt(2)
// < 6.31, and the same along y. L = 6.5 leaves room for rounding.
TEST_CASE("noise: a small step gives a small change", "[noise]") {
    constexpr double lipschitz = 6.5;
    lm::Xoshiro256ss rng(77);
    for (const auto& p : random_points(20000, 100.0, 12)) {
        const double hx = (2.0 * rng.uniform01() - 1.0) * 1e-3;
        const double hy = (2.0 * rng.uniform01() - 1.0) * 1e-3;
        const double change =
            gradient_noise2(p.x + hx, p.y + hy, 9) - gradient_noise2(p.x, p.y, 9);
        REQUIRE(std::fabs(change) <= lipschitz * (std::fabs(hx) + std::fabs(hy)) + 1e-12);
    }
}

// One-sided differences on both sides of a lattice line must agree. First
// derivatives catch a linear fade; second derivatives also catch the old cubic
// fade 3t^2 - 2t^3, so these pin down the quintic's smoothness.
TEST_CASE("noise is smooth across lattice lines", "[noise]") {
    constexpr std::uint64_t seed = 21;
    lm::Xoshiro256ss rng(13);
    for (const int line : {-37, -2, -1, 0, 1, 2, 53}) {
        for (int k = 0; k < 200; ++k) {
            const double along = (2.0 * rng.uniform01() - 1.0) * 50.0;
            for (const bool across_x : {true, false}) {
                // n as a function of the signed distance from the line.
                const auto n = [&](double t) {
                    return across_x ? gradient_noise2(line + t, along, seed)
                                    : gradient_noise2(along, line + t, seed);
                };
                REQUIRE(std::fabs(n(1e-9) - n(-1e-9)) < 1e-7);

                constexpr double h1 = 1e-6;
                const double d_left = (n(0.0) - n(-h1)) / h1;
                const double d_right = (n(h1) - n(0.0)) / h1;
                REQUIRE(std::fabs(d_left - d_right) < 1e-4);

                constexpr double h2 = 1e-4;
                const double dd_left = (n(0.0) - 2.0 * n(-h2) + n(-2.0 * h2)) / (h2 * h2);
                const double dd_right = (n(2.0 * h2) - 2.0 * n(h2) + n(0.0)) / (h2 * h2);
                REQUIRE(std::fabs(dd_left - dd_right) < 0.1);
            }
        }
    }
}

TEST_CASE("noise: different seeds give different noise", "[noise]") {
    const auto points = random_points(1000, 100.0, 14);
    int different = 0;
    for (const auto& p : points) {
        if (std::fabs(gradient_noise2(p.x, p.y, 1) - gradient_noise2(p.x, p.y, 2)) > 1e-3) {
            ++different;
        }
    }
    CHECK(different >= 900);
}

TEST_CASE("noise is not symmetric in x and y", "[noise]") {
    const auto points = random_points(1000, 100.0, 15);
    int different = 0;
    for (const auto& p : points) {
        if (std::fabs(gradient_noise2(p.x, p.y, 3) - gradient_noise2(p.y, p.x, 3)) > 1e-3) {
            ++different;
        }
    }
    CHECK(different >= 900);
}

TEST_CASE("noise hash uses all 16 gradients about equally", "[noise]") {
    std::array<int, 16> counts{};
    for (int iy = -128; iy < 128; ++iy) {
        for (int ix = -128; ix < 128; ++ix) {
            ++counts[lm::noise_lattice_hash(ix, iy, 7) >> 60];
        }
    }
    for (const int c : counts) {
        CHECK(c > 3686);  // 4096 - 10 %
        CHECK(c < 4506);  // 4096 + 10 %
    }
}

TEST_CASE("noise gradient table holds 16 evenly spaced unit vectors", "[noise]") {
    for (std::size_t k = 0; k < lm::noise_gradients.size(); ++k) {
        const auto& g = lm::noise_gradients[k];
        const double angle = static_cast<double>(k) * std::numbers::pi / 8.0;
        CHECK(std::fabs(std::hypot(g[0], g[1]) - 1.0) <= 1e-15);
        CHECK(std::fabs(g[0] - std::cos(angle)) <= 1e-15);
        CHECK(std::fabs(g[1] - std::sin(angle)) <= 1e-15);
    }
}

TEST_CASE("noise in metres is lattice noise at position / wavelength", "[noise]") {
    constexpr double wavelength = 3200.0;
    for (const auto& p : random_points(1000, 1e5, 16)) {
        REQUIRE(gradient_noise2_m(p.x, p.y, wavelength, 4) ==
                gradient_noise2(p.x / wavelength, p.y / wavelength, 4));
    }
}

// Two grids over the same area. Cell (i, j) of the coarse grid has the same
// centre as cell (3i + 1, 3j + 1) of a grid with three times the cells.
TEST_CASE("noise does not depend on the cell count", "[noise]") {
    const lm::Field2D<double> coarse(32, 32, 300.0, -4800.0, -4800.0);
    const lm::Field2D<double> fine(96, 96, 100.0, -4800.0, -4800.0);
    for (int j = 0; j < coarse.ny(); ++j) {
        for (int i = 0; i < coarse.nx(); ++i) {
            REQUIRE(coarse.cell_x(i) == fine.cell_x(3 * i + 1));
            REQUIRE(coarse.cell_y(j) == fine.cell_y(3 * j + 1));
            REQUIRE(gradient_noise2_m(coarse.cell_x(i), coarse.cell_y(j), 2000.0, 8) ==
                    gradient_noise2_m(fine.cell_x(3 * i + 1), fine.cell_y(3 * j + 1), 2000.0, 8));
        }
    }
}

TEST_CASE("noise rejects bad input", "[noise]") {
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();
    for (const double bad : {nan, inf, -inf, 0x1.0p52, -0x1.0p52}) {
        CHECK_THROWS_AS(gradient_noise2(bad, 0.0, 1), std::invalid_argument);
        CHECK_THROWS_AS(gradient_noise2(0.0, bad, 1), std::invalid_argument);
    }
    CHECK_NOTHROW(gradient_noise2(0x1.0p51, -0x1.0p51, 1));
    for (const double bad : {nan, inf, 0.0, -100.0}) {
        CHECK_THROWS_AS(gradient_noise2_m(1.0, 1.0, bad, 1), std::invalid_argument);
    }
    // A tiny wavelength overflows the quotient.
    CHECK_THROWS_AS(gradient_noise2_m(1e10, 0.0, 1e-300, 1), std::invalid_argument);
}
