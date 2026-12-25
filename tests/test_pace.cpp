#include <chrono>
#include <cstddef>
#include <limits>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>

#include "session/pace.hpp"

namespace {

lm::PaceMeter::Time at_s(double seconds) {
    return lm::PaceMeter::Time() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                       std::chrono::duration<double>(seconds));
}

}  // namespace

TEST_CASE("paces go one place at a time and stop at the ends", "[session][pace]") {
    const double order[] = {1000.0, 2000.0, 5000.0, 10000.0, 0.0};
    for (std::size_t k = 0; k < 5; ++k) {
        CHECK(lm::faster_pace(order[k]) == order[k < 4 ? k + 1 : 4]);
        CHECK(lm::slower_pace(order[k]) == order[k > 0 ? k - 1 : 0]);
    }
}

TEST_CASE("steps a second are the pace over the step", "[session][pace]") {
    CHECK(lm::steps_per_second(5000.0, 1000.0) == 5.0);
    CHECK(lm::steps_per_second(1000.0, 5000.0) == 0.2);
    CHECK(lm::steps_per_second(0.0, 1000.0) == 0.0);
    for (const double step : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(),
                              std::numeric_limits<double>::infinity()}) {
        INFO(step);
        CHECK_THROWS_AS(lm::steps_per_second(5000.0, step), std::invalid_argument);
    }
}

TEST_CASE("years and paces in words", "[session][pace]") {
    CHECK(lm::years_text(0.0) == "0");
    CHECK(lm::years_text(999.0) == "999");
    CHECK(lm::years_text(1000.0) == "1,000");
    CHECK(lm::years_text(400000.0) == "400,000");
    CHECK(lm::years_text(1234567.5) == "1,234,567.5");
    CHECK(lm::years_text(1e10) == "1e+10");
    CHECK(lm::pace_text(5000.0) == "5,000 yr a second");
    CHECK(lm::pace_text(0.0) == "as fast as it can");
    CHECK(lm::two_digits(3412.0) == 3400.0);
    CHECK(lm::two_digits(12750.0) == 13000.0);
}

TEST_CASE("typed years", "[session][pace]") {
    CHECK(lm::typed_years("2500") == 2500.0);
    CHECK(lm::typed_years("2,500") == 2500.0);
    CHECK(lm::typed_years(" 1 234 567.5") == 1234567.5);
    CHECK(lm::typed_years("1,234,567.5") == 1234567.5);
    CHECK(lm::typed_years("0.5") == 0.5);
    CHECK(lm::typed_years("1e3") == 1000.0);
    CHECK(lm::typed_years("-1,000") == -1000.0);
    for (const char* text : {"0,5", "2,5", "0,500", "1,2345", "1234,567", ",500", "2,500,",
                             "1.5,000", "", ",", "abc", "5 yr"}) {
        INFO(text);
        CHECK_FALSE(lm::typed_years(text));
    }
}

TEST_CASE("the pace meter goes by the last 3 s, or by two pictures", "[session][pace]") {
    lm::PaceMeter meter;
    CHECK_FALSE(meter.yr_per_s());
    const double years[] = {0.0, 0.0, 0.0, 3000.0, 6000.0};
    for (std::size_t k = 0; k < 5; ++k) {
        meter.add(at_s(static_cast<double>(k)), years[k]);
    }
    CHECK(meter.yr_per_s() == 2000.0);  // from 1 s to 4 s

    meter.clear();
    CHECK_FALSE(meter.yr_per_s());
    meter.add(at_s(0.0), 0.0);
    meter.add(at_s(5.0), 5000.0);
    CHECK(meter.yr_per_s() == 1000.0);

    meter.clear();
    meter.add(at_s(0.0), 0.0);
    meter.add(at_s(0.5), 5000.0);
    CHECK_FALSE(meter.yr_per_s());
}

TEST_CASE("a run falls short below nine tenths of its pace", "[session][pace]") {
    CHECK(lm::falls_short(5000.0, 4400.0));
    CHECK_FALSE(lm::falls_short(5000.0, 4600.0));
    CHECK_FALSE(lm::falls_short(0.0, 10.0));
}
