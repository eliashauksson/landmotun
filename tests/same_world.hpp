#pragma once

#include <catch2/catch_test_macros.hpp>

#include "core/hash.hpp"
#include "sim/world.hpp"

// All of a world's state, bit for bit. A field added to World belongs here.
inline void check_same(const lm::World& a, const lm::World& b) {
    CHECK(lm::hash_field(a.bedrock) == lm::hash_field(b.bedrock));
    CHECK(lm::hash_field(a.sediment) == lm::hash_field(b.sediment));
    CHECK(a.time_s == b.time_s);
    CHECK(a.forcing == b.forcing);
    CHECK(a.rng.state() == b.rng.state());
}
