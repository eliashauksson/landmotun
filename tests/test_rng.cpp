#include <array>
#include <cstdint>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>

#include "core/rng.hpp"

// Expected values were produced by compiling Sebastiano Vigna's reference C
// code (prng.di.unimi.it: splitmix.c and xoshiro256starstar.c, downloaded
// 2026-11-30) with a small driver, not by this implementation.

using lm::SplitMix64;
using lm::Xoshiro256ss;

TEST_CASE("SplitMix64 matches reference code, seed 0", "[rng]") {
    SplitMix64 g(0);
    CHECK(g.next() == 0xe220a8397b1dcdafULL);
    CHECK(g.next() == 0x6e789e6aa1b965f4ULL);
    CHECK(g.next() == 0x06c45d188009454fULL);
    CHECK(g.next() == 0xf88bb8a8724c81ecULL);
    CHECK(g.next() == 0x1b39896a51a8749bULL);
}

TEST_CASE("SplitMix64 matches reference code, seed 1234567", "[rng]") {
    SplitMix64 g(1234567);
    CHECK(g.next() == 0x599ed017fb08fc85ULL);
    CHECK(g.next() == 0x2c73f08458540fa5ULL);
    CHECK(g.next() == 0x883ebce5a3f27c77ULL);
    CHECK(g.next() == 0x3fbef740e9177b3fULL);
    CHECK(g.next() == 0xe3b8346708cb5ecdULL);
}

TEST_CASE("splitmix64_mix is the stateless SplitMix64 output", "[rng]") {
    for (std::uint64_t seed : {0ULL, 1ULL, 42ULL, 0xffffffffffffffffULL}) {
        SplitMix64 g(seed);
        CHECK(g.next() == lm::splitmix64_mix(seed + SplitMix64::increment));
    }
}

TEST_CASE("xoshiro256** matches reference code, state {1,2,3,4}", "[rng]") {
    auto g = Xoshiro256ss::from_state({1, 2, 3, 4});
    CHECK(g.next() == 0x0000000000002d00ULL);
    CHECK(g.next() == 0x0000000000000000ULL);
    CHECK(g.next() == 0x000000005a007080ULL);
    CHECK(g.next() == 0x10e0000000009d80ULL);
    CHECK(g.next() == 0x10e0b61ce1009d80ULL);
}

TEST_CASE("xoshiro256** seeded from SplitMix64 matches reference code, seed 42", "[rng]") {
    Xoshiro256ss g(42);
    const Xoshiro256ss::State expected_state = {
        0xbdd732262feb6e95ULL, 0x28efe333b266f103ULL, 0x47526757130f9f52ULL,
        0x581ce1ff0e4ae394ULL};
    CHECK(g.state() == expected_state);

    CHECK(g.next() == 0x15780b2e0c2ec716ULL);
    CHECK(g.next() == 0x6104d9866d113a7eULL);
    CHECK(g.next() == 0xae17533239e499a1ULL);
    CHECK(g.next() == 0xecb8ad4703b360a1ULL);
    CHECK(g.next() == 0xfde6dc7fe2ec5e64ULL);
}

TEST_CASE("xoshiro256** rejects an all-zero state", "[rng]") {
    CHECK_THROWS_AS(Xoshiro256ss::from_state({0, 0, 0, 0}), std::invalid_argument);
}

TEST_CASE("xoshiro256** state round-trips mid-stream", "[rng]") {
    Xoshiro256ss a(7);
    for (int k = 0; k < 100; ++k) {
        a.next();
    }
    auto b = Xoshiro256ss::from_state(a.state());
    for (int k = 0; k < 100; ++k) {
        REQUIRE(a.next() == b.next());
    }
}

TEST_CASE("same seed repeats, different seeds differ", "[rng]") {
    Xoshiro256ss a(123);
    Xoshiro256ss b(123);
    Xoshiro256ss c(124);
    bool any_difference = false;
    for (int k = 0; k < 16; ++k) {
        const std::uint64_t va = a.next();
        REQUIRE(va == b.next());
        any_difference = any_difference || (va != c.next());
    }
    CHECK(any_difference);
}

TEST_CASE("u64_to_unit_double maps the top 53 bits exactly", "[rng]") {
    CHECK(lm::u64_to_unit_double(0) == 0.0);
    CHECK(lm::u64_to_unit_double(1ULL << 63) == 0.5);
    // Low 11 bits are discarded.
    CHECK(lm::u64_to_unit_double(0x7ffULL) == 0.0);
    CHECK(lm::u64_to_unit_double(0x800ULL) == 0x1.0p-53);
    // Largest input gives the largest double below 1, never 1 itself.
    CHECK(lm::u64_to_unit_double(~0ULL) == 1.0 - 0x1.0p-53);
    CHECK(lm::u64_to_unit_double(~0ULL) < 1.0);
}

TEST_CASE("uniform01 stays in [0, 1) with a plausible mean", "[rng]") {
    Xoshiro256ss g(2026);
    constexpr int n = 100000;
    double sum = 0.0;
    for (int k = 0; k < n; ++k) {
        const double u = g.uniform01();
        REQUIRE(u >= 0.0);
        REQUIRE(u < 1.0);
        sum += u;
    }
    // Deterministic (fixed seed). Standard error of the mean is about 0.0009,
    // so 0.005 is more than 5 sigma.
    const double mean = sum / n;
    CHECK(mean > 0.495);
    CHECK(mean < 0.505);
}
