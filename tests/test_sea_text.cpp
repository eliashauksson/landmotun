// What the bar says about a sea that moves (session/sea_text.hpp).

#include <memory>

#include <catch2/catch_test_macros.hpp>

#include "core/sea_level.hpp"
#include "core/units.hpp"
#include "session/sea_text.hpp"

TEST_CASE("the bar's text says the sea's level and its part of the cycle", "[session][sea]") {
    constexpr lm::SeaCurve ice_age{120.0, 80'000.0, 10'000.0, 10'000.0};
    const lm::SeaText widest = lm::widest_sea_text(ice_age);
    const auto text_at = [&](double years) {
        lm::MapData map;
        map.world.sea = ice_age;
        map.world.time_s = years * lm::seconds_per_year;
        auto water = std::make_shared<lm::GroundWater>();
        water->fill.sea_level_m = lm::sea_level_at(ice_age, map.world.time_s);
        map.water = water;
        const lm::SeaText text = lm::sea_text(map);
        CAPTURE(years, text.level, text.part);
        CHECK(widest.level.size() >= text.level.size());
        CHECK(widest.part.size() >= text.part.size());
        return text;
    };
    CHECK(text_at(0.0) == lm::SeaText{"sea 0 m", "falling, 80,000 yr left"});
    CHECK(text_at(40'000.0) == lm::SeaText{"sea -60 m", "falling, 40,000 yr left"});
    CHECK(text_at(85'000.0) == lm::SeaText{"sea -60 m", "rising, 5,000 yr left"});
    CHECK(text_at(95'000.0) == lm::SeaText{"sea 0 m", "high, 5,000 yr left"});
    CHECK(text_at(240.0).level == "sea 0 m");  // -0.36 m
}
