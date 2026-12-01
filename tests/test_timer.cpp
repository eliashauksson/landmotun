#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/timer.hpp"

TEST_CASE("timer: one entry when the scope ends", "[timer]") {
    std::vector<lm::Timing> timings;
    {
        const lm::ScopedTimer timer("stage", timings);
        CHECK(timings.empty());
    }
    REQUIRE(timings.size() == 1);
    CHECK(timings[0].name == "stage");
    CHECK(timings[0].seconds >= 0.0);
}

TEST_CASE("timer: entries are added in the order the scopes end", "[timer]") {
    std::vector<lm::Timing> timings;
    {
        const lm::ScopedTimer outer("outer", timings);
        { const lm::ScopedTimer inner("inner", timings); }
    }
    { const lm::ScopedTimer later("later", timings); }
    REQUIRE(timings.size() == 3);
    CHECK(timings[0].name == "inner");
    CHECK(timings[1].name == "outer");
    CHECK(timings[2].name == "later");
    // The outer scope holds the whole of the inner one.
    CHECK(timings[1].seconds >= timings[0].seconds);
}
