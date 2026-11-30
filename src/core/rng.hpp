#pragma once

// Self-written random number generators (D13). Never use std:: random
// distributions: their output differs between standard library
// implementations, which would break reproducibility. For the same reason
// these classes deliberately do NOT provide result_type/min()/max(), so they
// cannot be passed to std:: distributions by accident.
//
// References: Sebastiano Vigna's public-domain C code at prng.di.unimi.it
// (splitmix.c, xoshiro256starstar.c). Known-answer tests in tests/test_rng.cpp
// were produced by compiling that reference code.

#include <array>
#include <cstdint>
#include <stdexcept>

namespace lm {

// SplitMix64 output function ("finaliser"): a stateless bijection on 64-bit
// integers with good avalanche. Also usable as an integer hash.
constexpr std::uint64_t splitmix64_mix(std::uint64_t z) {
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// SplitMix64: 64-bit state, used for seeding other generators.
class SplitMix64 {
public:
    static constexpr std::uint64_t increment = 0x9e3779b97f4a7c15ULL;

    explicit constexpr SplitMix64(std::uint64_t seed) : state_(seed) {}

    constexpr std::uint64_t next() {
        state_ += increment;
        return splitmix64_mix(state_);
    }

    constexpr std::uint64_t state() const { return state_; }

private:
    std::uint64_t state_;
};

// Maps the top 53 bits of x to a double in [0, 1) with spacing 2^-53.
// Exact: every result is representable, and 1.0 is never returned.
constexpr double u64_to_unit_double(std::uint64_t x) {
    return static_cast<double>(x >> 11) * 0x1.0p-53;
}

// xoshiro256** 1.0: 256-bit state, the general-purpose stream generator.
class Xoshiro256ss {
public:
    using State = std::array<std::uint64_t, 4>;

    // Fills the state with four consecutive SplitMix64(seed) outputs, as the
    // reference code recommends. SplitMix64 outputs never repeat within its
    // period, so the state is never all zero.
    explicit constexpr Xoshiro256ss(std::uint64_t seed) {
        SplitMix64 sm(seed);
        for (auto& word : s_) {
            word = sm.next();
        }
    }

    // Restores an exact state, e.g. from a snapshot. All-zero is invalid (the
    // generator would output zeros forever).
    static Xoshiro256ss from_state(const State& s) {
        if (s[0] == 0 && s[1] == 0 && s[2] == 0 && s[3] == 0) {
            throw std::invalid_argument("Xoshiro256ss: state must not be all zero");
        }
        Xoshiro256ss g(0);
        g.s_ = s;
        return g;
    }

    constexpr std::uint64_t next() {
        const std::uint64_t result = rotl(s_[1] * 5, 7) * 9;
        const std::uint64_t t = s_[1] << 17;

        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];

        s_[2] ^= t;

        s_[3] = rotl(s_[3], 45);

        return result;
    }

    // Uniform double in [0, 1), from the top 53 bits of next().
    constexpr double uniform01() { return u64_to_unit_double(next()); }

    constexpr const State& state() const { return s_; }

private:
    static constexpr std::uint64_t rotl(std::uint64_t x, int k) {
        return (x << k) | (x >> (64 - k));
    }

    State s_{};
};

}  // namespace lm
