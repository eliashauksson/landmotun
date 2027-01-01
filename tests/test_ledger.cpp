#include <limits>
#include <cmath>
#include <catch2/catch_test_macros.hpp>

#include "core/ledger.hpp"

TEST_CASE("CompensatedSum: keeps what a large term would swallow", "[ledger]") {
    // The exact sum is 2. Plain summation and Kahan's original method give 0.
    lm::CompensatedSum sum;
    for (const double x : {1.0, 1e100, 1.0, -1e100}) {
        sum.add(x);
    }
    CHECK(sum.value() == 2.0);
}

TEST_CASE("CompensatedSum: many small terms after a large one", "[ledger]") {
    // 1 is half the spacing of doubles at 2^53, so adding 1 to it one at a time
    // changes nothing in plain summation.
    lm::CompensatedSum sum;
    sum.add(9007199254740992.0);
    for (int i = 0; i < 1000; ++i) {
        sum.add(1.0);
    }
    CHECK(sum.value() == 9007199254741992.0);
}

TEST_CASE("CompensatedSum: a sum of sums keeps what each of them had kept", "[ledger]") {
    // 2^60 swallows what comes before it in its sum, and the other sum's 2^60 too.
    lm::CompensatedSum first;
    lm::CompensatedSum second;
    for (const double x : {3.0, 1152921504606846976.0}) {
        first.add(x);
    }
    for (const double x : {5.0, -1152921504606846976.0, 0.25}) {
        second.add(x);
    }
    first.add(second);
    CHECK(first.value() == 8.25);
}

TEST_CASE("Ledger: the residual is what is unaccounted for", "[ledger]") {
    lm::Ledger ledger;
    ledger.storage_start.add(100.0);
    ledger.inputs.add(30.0);
    ledger.inputs.add(20.0);
    ledger.outputs.add(40.0);
    ledger.storage_end.add(106.0);
    CHECK(ledger.residual() == 4.0);
    // Relative to the largest total, here the storage at the end.
    CHECK(ledger.relative_residual() == 4.0 / 106.0);

    // More there at the end than is accounted for.
    ledger.storage_end.add(14.0);
    CHECK(ledger.residual() == -10.0);
    CHECK(ledger.relative_residual() == 10.0 / 120.0);
}

TEST_CASE("Ledger: an empty ledger balances", "[ledger]") {
    const lm::Ledger ledger;
    CHECK(ledger.residual() == 0.0);
    CHECK(ledger.relative_residual() == 0.0);
}

TEST_CASE("Ledger: input with nothing to show for it", "[ledger]") {
    lm::Ledger ledger;
    ledger.inputs.add(8.0);
    CHECK(ledger.residual() == 8.0);
    CHECK(ledger.relative_residual() == 1.0);
}

TEST_CASE("half_spacing is half the step to the next double away from 0", "[ledger]") {
    for (const double z : {0.0, -0.0, 1.0, -1.0, 1234.5678, -0.1, 4503599627370496.0, 1e-310,
                           std::numeric_limits<double>::max() / 4.0}) {
        const double magnitude = std::abs(z);
        const double next = std::nextafter(magnitude, std::numeric_limits<double>::infinity());
        CHECK(lm::half_spacing(z) == 0.5 * (next - magnitude));
    }
}
