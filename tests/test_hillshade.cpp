#include <cmath>
#include <numbers>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/field2d.hpp"
#include "sim/hillshade.hpp"

using Catch::Matchers::WithinAbs;

namespace {

// z = east_slope * x + north_slope * y. dx is deliberately not 1.
lm::Field2D<double> plane(double east_slope, double north_slope) {
    lm::Field2D<double> z(6, 5, 20.0);
    for (int j = 0; j < z.ny(); ++j) {
        for (int i = 0; i < z.nx(); ++i) {
            z(i, j) = east_slope * z.cell_x(i) + north_slope * z.cell_y(j);
        }
    }
    return z;
}

// Interior cells only: replicated edge neighbours flatten the outermost ones.
void check_interior(const lm::Field2D<double>& shade, double expected) {
    for (int j = 1; j < shade.ny() - 1; ++j) {
        for (int i = 1; i < shade.nx() - 1; ++i) {
            CAPTURE(i, j);
            CHECK_THAT(shade(i, j), WithinAbs(expected, 1e-12));
        }
    }
}

}  // namespace

TEST_CASE("hillshade: flat ground gives sin(altitude) everywhere", "[hillshade]") {
    const lm::Field2D<double> z(4, 3, 20.0, 0.0, 0.0, 123.0);
    const auto shade = lm::hillshade(z, 315.0, 30.0);
    for (const double v : shade.values()) {
        CHECK_THAT(v, WithinAbs(0.5, 1e-12));
    }
}

// Sun from the north-west at 45 degrees: (east, north, up) = (-1/2, 1/2,
// sqrt(1/2)). A slope of 1/2 has the normal below, over sqrt(1.25).
TEST_CASE("hillshade: ground rising eastwards faces the north-west sun", "[hillshade]") {
    // normal (-0.5, 0, 1)
    const double expected = (0.25 + std::numbers::sqrt2 / 2.0) / std::sqrt(1.25);
    check_interior(lm::hillshade(plane(0.5, 0.0)), expected);
}

TEST_CASE("hillshade: ground rising northwards faces away from it", "[hillshade]") {
    // normal (0, -0.5, 1)
    const double expected = (-0.25 + std::numbers::sqrt2 / 2.0) / std::sqrt(1.25);
    check_interior(lm::hillshade(plane(0.0, 0.5)), expected);
}

TEST_CASE("hillshade: azimuth is clockwise from north", "[hillshade]") {
    // Azimuth 90 is due east: (sqrt(1/2), 0, sqrt(1/2)). Ground rising
    // westwards, normal (0.5, 0, 1), faces it.
    const double expected = 1.5 * (std::numbers::sqrt2 / 2.0) / std::sqrt(1.25);
    check_interior(lm::hillshade(plane(-0.5, 0.0), 90.0, 45.0), expected);
}

TEST_CASE("hillshade: ground facing away steeply is clamped to 0", "[hillshade]") {
    check_interior(lm::hillshade(plane(-10.0, 10.0)), 0.0);
}

TEST_CASE("hillshade: a replicated edge halves the slope across it", "[hillshade]") {
    const auto shade = lm::hillshade(plane(0.5, 0.0));
    // West edge, interior row: the slope reads 0.25.
    const double expected = (0.125 + std::numbers::sqrt2 / 2.0) / std::sqrt(1.0625);
    CHECK_THAT(shade(0, 2), WithinAbs(expected, 1e-12));
}

TEST_CASE("hillshade: invalid arguments are rejected", "[hillshade]") {
    CHECK_THROWS_AS(lm::hillshade(lm::Field2D<double>{}), std::invalid_argument);
    CHECK_THROWS_AS(lm::hillshade(plane(0.0, 0.0), std::nan(""), 45.0), std::invalid_argument);
}
