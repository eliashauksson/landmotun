#pragma once

#include <filesystem>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "core/hash.hpp"
#include "io/snapshot.hpp"
#include "sim/world.hpp"

// All of a world's state, bit for bit. A field added to World belongs here.
inline void check_same(const lm::World& a, const lm::World& b) {
    CHECK(lm::hash_field(a.bedrock) == lm::hash_field(b.bedrock));
    CHECK(lm::hash_field(a.sediment) == lm::hash_field(b.sediment));
    CHECK(a.time_s == b.time_s);
    CHECK(a.forcing == b.forcing);
    CHECK(a.rng.state() == b.rng.state());
}

// The world as it comes back from a snapshot file of this name.
inline lm::World save_and_load(const lm::World& world, const std::string& name) {
    const std::filesystem::path path = std::filesystem::path(LM_TEST_TMP_DIR) / name;
    lm::write_snapshot(path, lm::to_snapshot(world, ""));
    const lm::LoadedWorld loaded =
        lm::world_from_snapshot(lm::read_snapshot(path), {99.0, 99.0});
    CHECK_FALSE(loaded.forcing_from_fallback);
    return loaded.world;
}
