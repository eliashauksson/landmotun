#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "io/snapshot.hpp"
#include "sim/world.hpp"

// All of a world's state, bit for bit (lm::world_difference names what differs).
inline void check_same(const lm::World& a, const lm::World& b) {
    // The part's name, so that a failure says what differs.
    CHECK(lm::world_difference(a, b).value_or("same") == "same");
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
