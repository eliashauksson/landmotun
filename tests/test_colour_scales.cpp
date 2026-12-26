#include <array>
#include <cstddef>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/colour_scales.hpp"

using Catch::Matchers::WithinAbs;
using lm::GroundColour;

namespace {

void check_colour(const std::array<double, 3>& actual, const std::array<double, 3>& expected) {
    for (std::size_t c = 0; c < 3; ++c) {
        INFO("channel " << c);
        CHECK_THAT(actual[c], WithinAbs(expected[c], 1e-12));
    }
}

}  // namespace

TEST_CASE("the colour scale runs from its first stop to its last") {
    for (const GroundColour ground :
         {GroundColour::area, GroundColour::sediment, GroundColour::hardness}) {
        check_colour(lm::scale_colour(ground, 0.0), {0.267, 0.005, 0.329});
        // Halfway between the first two of six stops.
        check_colour(lm::scale_colour(ground, 0.1), {0.2605, 0.135, 0.4295});
        check_colour(lm::scale_colour(ground, 1.0), {0.993, 0.906, 0.144});
        check_colour(lm::scale_colour(ground, -1.0), {0.267, 0.005, 0.329});
        check_colour(lm::scale_colour(ground, 2.0), {0.993, 0.906, 0.144});
    }
}

TEST_CASE("the uplift's scale is purple where ground sinks, grey where it stays and orange "
          "where it rises") {
    check_colour(lm::scale_colour(GroundColour::uplift, 0.0), {0.416, 0.318, 0.639});
    // Halfway between the first two of five stops.
    check_colour(lm::scale_colour(GroundColour::uplift, 0.125), {0.508, 0.4315, 0.6995});
    check_colour(lm::scale_colour(GroundColour::uplift, 0.25), {0.600, 0.545, 0.760});
    check_colour(lm::scale_colour(GroundColour::uplift, 0.5), {0.930, 0.920, 0.910});
    check_colour(lm::scale_colour(GroundColour::uplift, 0.75), {0.980, 0.720, 0.390});
    check_colour(lm::scale_colour(GroundColour::uplift, 1.0), {0.880, 0.510, 0.080});
    // The natural ground's scale is the height's.
    CHECK(lm::scale_of(GroundColour::natural).data() == lm::height_ramp.data());
}

// The pictures' check takes these from here for both sides, so it cannot tell a changed one.
TEST_CASE("the ground has five colours and half of the light's shades on four of them") {
    CHECK(lm::ground_colours == std::array{GroundColour::natural, GroundColour::area,
                                           GroundColour::uplift, GroundColour::sediment,
                                           GroundColour::hardness});
    CHECK(lm::ground_light_share == 0.5);
}

TEST_CASE("a river's colour stands out from the ground's") {
    constexpr std::array<double, 3> near_white = {0.95, 0.97, 1.0};
    constexpr std::array<double, 3> dark_blue = {0.04, 0.07, 0.24};
    constexpr std::array<double, 3> blue = {0.16, 0.51, 1.0};
    CHECK(lm::river_over(GroundColour::sediment, 0.49) == near_white);
    CHECK(lm::river_over(GroundColour::sediment, 0.5) == dark_blue);
    CHECK(lm::river_over(GroundColour::sediment, 0.51) == dark_blue);
    for (const double t : {0.1, 0.5, 0.9}) {
        CHECK(lm::river_over(GroundColour::uplift, t) == dark_blue);
    }
    CHECK(lm::river_over(GroundColour::hardness, 0.49) == blue);
    CHECK(lm::river_over(GroundColour::hardness, 0.51) == blue);
    CHECK_THROWS_AS(lm::river_over(GroundColour::natural, 0.49), std::invalid_argument);
    CHECK_THROWS_AS(lm::river_over(GroundColour::area, 0.49), std::invalid_argument);
}
