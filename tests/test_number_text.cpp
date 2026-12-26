#include <cstdint>
#include <limits>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "core/number_text.hpp"

TEST_CASE("numbers in words", "[core][number_text]") {
    CHECK(lm::number_text(0.05) == "0.05");
    CHECK(lm::number_text(1.5e-5) == "1.5e-5");
    CHECK(lm::number_text(1e-6) == "1e-6");
    CHECK(lm::number_text(1e-12) == "1e-12");
    CHECK(lm::number_text(1e10) == "1e+10");
    CHECK(lm::number_text(-1234567.5) == "-1234567.5");
    CHECK(lm::number_text(-0.0) == "0");
}

TEST_CASE("commas stand between groups of three digits", "[core][number_text]") {
    CHECK(lm::grouped_text(0.0) == "0");
    CHECK(lm::grouped_text(-0.0) == "0");
    CHECK(lm::grouped_text(999.0) == "999");
    CHECK(lm::grouped_text(1000.0) == "1,000");
    CHECK(lm::grouped_text(400000.0) == "400,000");
    CHECK(lm::grouped_text(1234567.5) == "1,234,567.5");
    CHECK(lm::grouped_text(1e10) == "1e+10");
}

TEST_CASE("two digits are the number written with them", "[core][number_text]") {
    CHECK(lm::two_digits(3412.0) == 3400.0);
    CHECK(lm::two_digits(12750.0) == 13000.0);
    CHECK(lm::two_digits(1250.0) == 1200.0);  // a tie, to the even digit
    CHECK(lm::two_digits(0.0) == 0.0);
    // Dividing and rounding gives the double beside it.
    CHECK(lm::two_digits(1.4999e-5) == 1.5e-5);
    CHECK(lm::two_digits(2.9001e-10) == 2.9e-10);
    CHECK(lm::two_digits_within(3412.0, 15.625, 5000.0) == 3400.0);
    CHECK(lm::two_digits_within(15.625, 15.625, 5000.0) == 15.625);  // not 16
    CHECK(lm::two_digits_within(24.42, 24.41, 5000.0) == 24.41);     // not 24
    CHECK(lm::two_digits_within(4960.0, 15.625, 4960.0) == 4960.0);  // not 5000
    CHECK(lm::two_digits_within(4955.0, 15.625, 4960.0) == 4960.0);
}

TEST_CASE("typed numbers", "[core][number_text]") {
    CHECK(lm::typed_number("2500") == 2500.0);
    CHECK(lm::typed_number("2,500") == 2500.0);
    CHECK(lm::typed_number(" 1 234 567.5") == 1234567.5);
    CHECK(lm::typed_number("1,234,567.5") == 1234567.5);
    CHECK(lm::typed_number("0.5") == 0.5);
    CHECK(lm::typed_number("1e3") == 1000.0);
    CHECK(lm::typed_number("-1,000") == -1000.0);
    for (const char* text : {"0,5", "2,5", "0,500", "1,2345", "1234,567", ",500", "2,500,",
                             "1.5,000", "", ",", "abc", "5 yr"}) {
        INFO(text);
        CHECK_FALSE(lm::typed_number(text));
    }
}

TEST_CASE("a whole number is typed with digits only", "[core][number_text]") {
    constexpr auto most =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    const auto typed = [](std::string_view text) { return lm::typed_whole(text, 0, most); };
    CHECK(typed("0") == 0);
    CHECK(typed("9223372036854775807") == most);
    CHECK_FALSE(typed("9223372036854775808"));
    CHECK_FALSE(typed("18446744073709551617"));
    CHECK_FALSE(typed("-1"));
    CHECK_FALSE(typed("1.5"));
    CHECK_FALSE(typed(""));
    CHECK_FALSE(lm::typed_whole("1", 2, 16384));
}
