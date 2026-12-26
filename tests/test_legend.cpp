#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "session/legend.hpp"

namespace {

using Labels = std::vector<std::string>;

}  // namespace

TEST_CASE("the natural ground's legend has its heights in whole metres", "[session][legend]") {
    lm::LegendInput input{.heights_m = {-300.0, 1234.6}, .from_sea_level = true};
    const lm::Legend legend = lm::legend_of(lm::GroundColour::natural, input);
    CHECK(legend.height);
    CHECK_FALSE(legend.two_kinds);
    CHECK(legend.labels == Labels{"0 m", "1,235 m"});

    input.from_sea_level = false;
    CHECK(lm::legend_of(lm::GroundColour::natural, input).labels == Labels{"-300 m", "1,235 m"});
    input.heights_m.low = -0.3;
    CHECK(lm::legend_of(lm::GroundColour::natural, input).labels.front() == "0 m");

    // A map under the sea.
    input = {.heights_m = {-300.0, -50.0}, .from_sea_level = true};
    CHECK(lm::legend_of(lm::GroundColour::natural, input).labels == Labels{"0 m", "0 m"});
}

TEST_CASE("the drainage area's legend has the geometric mean in the middle",
          "[session][legend]") {
    lm::LegendInput input{.areas_m2 = {100.0 * 100.0, 100e6}};
    const lm::Legend legend = lm::legend_of(lm::GroundColour::area, input);
    CHECK_FALSE(legend.height);
    CHECK_FALSE(legend.two_kinds);
    CHECK(legend.labels == Labels{"0.01", "1", "100 km²"});

    input.areas_m2.high = 2621e6;
    CHECK(lm::legend_of(lm::GroundColour::area, input).labels ==
          Labels{"0.01", "5.1", "2,600 km²"});
}

TEST_CASE("the legends of uplift, hardness and sediment", "[session][legend]") {
    const lm::LegendInput input{.uplift_m_per_yr = 0.002};
    const lm::Legend uplift = lm::legend_of(lm::GroundColour::uplift, input);
    CHECK_FALSE(uplift.height);
    CHECK(uplift.two_sided);
    CHECK(uplift.labels == Labels{"-2", "0", "2 mm/yr"});
    CHECK(lm::legend_of(lm::GroundColour::uplift, {.uplift_m_per_yr = 0.0}).labels ==
          Labels{"0", "0", "0 mm/yr"});
    CHECK(lm::legend_of(lm::GroundColour::uplift, {.uplift_m_per_yr = 1.234567891e-3}).labels ==
          Labels{"-1.23", "0", "1.23 mm/yr"});

    const lm::Legend hardness = lm::legend_of(lm::GroundColour::hardness, input);
    CHECK(hardness.two_kinds);
    CHECK(hardness.labels == Labels{"hard", "soft"});

    const lm::Legend sediment = lm::legend_of(lm::GroundColour::sediment, input);
    CHECK_FALSE(sediment.height);
    CHECK_FALSE(sediment.two_sided);
    CHECK_FALSE(sediment.two_kinds);
    CHECK(sediment.labels == Labels{"1 cm", "10 cm", "1 m", "10 m", "100 m"});
}
