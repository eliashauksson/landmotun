#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/hash.hpp"
#include "sim/terrain.hpp"
#include "sim/world.hpp"

namespace {

lm::TerrainConfig terrain_config(std::uint64_t seed, double base_wavelength_m, double relief_m,
                                 int octaves, double lacunarity, double gain) {
    return {seed, base_wavelength_m, relief_m, octaves, lacunarity, gain};
}

// Kept inline, not read from configs/, so that changing the shipped defaults
// does not move the golden hash. At 256 cells dx is 200 m, so the 7th octave
// (400 m = 2 dx) is kept and the 8th (200 m) is left out.
lm::Config golden_config() {
    lm::Config c;
    c.map = {51200.0, 256, 256};
    c.terrain = terrain_config(7, 25600.0, 1500.0, 8, 2.0, 0.5);
    return c;
}

double height(const lm::TerrainConfig& t, double x_m, double y_m, double dx_m) {
    return lm::fbm_height_m(x_m, y_m, lm::fbm_octaves(t), t.relief_m, dx_m);
}

bool all_equal_to(const lm::Field2D<double>& field, double expected) {
    const auto values = field.values();
    return std::all_of(values.begin(), values.end(),
                       [expected](double v) { return v == expected; });
}

}  // namespace

// The expected values here and in the golden test come from a separate Python
// implementation written from the definitions in sim/noise.hpp and
// sim/terrain.hpp (2026-11-30), not from this code. If one fails, all
// generated terrain has changed.
TEST_CASE("fbm octaves and heights match the frozen definition", "[terrain]") {
    const auto octaves = lm::fbm_octaves(terrain_config(1, 25600.0, 1500.0, 3, 2.0, 0.5));
    REQUIRE(octaves.size() == 3);
    CHECK(octaves[0].seed == 0x910a2dec89025cc1ULL);
    CHECK(octaves[0].offset_x == 0x1.7dd71b42cb1ddp-1);
    CHECK(octaves[0].offset_y == 0x1.f12745ddf664ap-1);
    CHECK(octaves[1].seed == 0x71c18690ee42c90bULL);
    CHECK(octaves[1].offset_x == 0x1.c6ed53634406cp-2);
    CHECK(octaves[1].offset_y == 0x1.869a17ff202a0p-1);
    CHECK(octaves[2].seed == 0xe099ec6cd7363ca5ULL);
    CHECK(octaves[2].offset_x == 0x1.0bcf761e244f0p-1);
    CHECK(octaves[2].offset_y == 0x1.245c6378d5f8ep-2);
    CHECK(octaves[2].wavelength_m == 6400.0);
    CHECK(octaves[2].amplitude == 0.25);

    const auto a = terrain_config(1, 25600.0, 1500.0, 8, 2.0, 0.5);
    CHECK(height(a, 50.0, 50.0, 100.0) == 0x1.9c8d2d573810fp+8);
    CHECK(height(a, 25600.0, 25600.0, 100.0) == 0x1.686a23f721e71p+8);
    CHECK(height(terrain_config(42, 10000.0, 800.0, 6, 1.9, 0.6), 12345.678, 9876.543, 25.0) ==
          -0x1.6196b32f269ddp+5);
    CHECK(height(terrain_config(0, 3000.0, 10.0, 5, 3.0, 1.0), -777.25, 4321.5, 200.0) ==
          0x1.7a4e3aa4ce2cep-1);
}

TEST_CASE("terrain golden hash at 256 x 256", "[terrain][golden]") {
    const lm::World world = lm::generate_world(golden_config());
    CHECK(lm::hash_field(world.bedrock) == 0xa485ae217d71aba7ULL);
}

TEST_CASE("generate_world: grid, cell centres and empty sediment", "[terrain]") {
    lm::Config c = golden_config();
    c.map = {2000.0, 20, 10};
    const lm::World world = lm::generate_world(c);

    REQUIRE(world.bedrock.nx() == 20);
    REQUIRE(world.bedrock.ny() == 10);
    CHECK(world.bedrock.dx() == 100.0);
    CHECK(world.bedrock.origin_x() == 0.0);
    CHECK(world.bedrock.origin_y() == 0.0);
    CHECK(world.bedrock(3, 7) == height(c.terrain, 350.0, 750.0, 100.0));

    REQUIRE(world.sediment.nx() == 20);
    REQUIRE(world.sediment.ny() == 10);
    CHECK(world.sediment.dx() == 100.0);
    CHECK(all_equal_to(world.sediment, 0.0));
    CHECK(lm::hash_field(world.elevation()) == lm::hash_field(world.bedrock));
}

TEST_CASE("World::elevation adds the layers", "[terrain]") {
    lm::World world;
    world.bedrock = lm::Field2D<double>(2, 2, 1.0, 0.0, 0.0, 10.0);
    world.sediment = lm::Field2D<double>(2, 2, 1.0, 0.0, 0.0, 0.5);
    CHECK(all_equal_to(world.elevation(), 10.5));
}

TEST_CASE("terrain: the seed decides the map", "[terrain]") {
    lm::Config c = golden_config();
    c.map = {51200.0, 64, 64};
    const auto first = lm::hash_field(lm::generate_bedrock(c));
    CHECK(lm::hash_field(lm::generate_bedrock(c)) == first);
    c.terrain.seed = 8;
    CHECK(lm::hash_field(lm::generate_bedrock(c)) != first);
}

TEST_CASE("terrain: heights stay within the relief", "[terrain]") {
    lm::Config c = golden_config();
    c.map = {51200.0, 128, 128};
    for (std::uint64_t seed = 0; seed < 5; ++seed) {
        c.terrain.seed = seed;
        const lm::Field2D<double> z = lm::generate_bedrock(c);
        const auto [lo, hi] = std::minmax_element(z.values().begin(), z.values().end());
        CHECK(*lo >= -c.terrain.relief_m);
        CHECK(*hi <= c.terrain.relief_m);
        // Not merely bounded: the map really uses a good part of the range.
        CHECK(*hi - *lo > 0.3 * c.terrain.relief_m);
    }
}

TEST_CASE("terrain: zero relief is flat", "[terrain]") {
    lm::Config c = golden_config();
    c.map = {51200.0, 32, 32};
    c.terrain.relief_m = 0.0;
    CHECK(all_equal_to(lm::generate_bedrock(c), 0.0));
}

TEST_CASE("terrain: an octave of exactly 2 dx is kept, a shorter one is not", "[terrain]") {
    const lm::TerrainConfig t = terrain_config(1, 25600.0, 1500.0, 8, 2.0, 0.5);
    const auto octaves = lm::fbm_octaves(t);
    REQUIRE(octaves[7].wavelength_m == 200.0);
    CHECK(lm::fbm_kept_octaves(octaves, 100.0) == 8);
    CHECK(lm::fbm_kept_octaves(octaves, 100.001) == 7);
    CHECK(lm::fbm_kept_octaves(octaves, 200.0) == 7);
    CHECK(lm::fbm_kept_octaves(octaves, 1.0) == 8);
    CHECK(lm::fbm_kept_octaves(octaves, 20000.0) == 0);

    // Changing the last octave changes the height only where it is kept.
    auto altered = octaves;
    altered[7].seed += 1;
    const auto at = [&t](const std::vector<lm::FbmOctave>& list, double dx_m) {
        return lm::fbm_height_m(1234.5, 6789.0, list, t.relief_m, dx_m);
    };
    CHECK(at(altered, 100.0) != at(octaves, 100.0));
    CHECK(at(altered, 100.001) == at(octaves, 100.001));
}

TEST_CASE("terrain: height depends on dx only through the kept octaves", "[terrain]") {
    const lm::TerrainConfig t = terrain_config(1, 25600.0, 1500.0, 8, 2.0, 0.5);
    CHECK(height(t, 1234.5, 6789.0, 100.0) == height(t, 1234.5, 6789.0, 10.0));
    CHECK(height(t, 1234.5, 6789.0, 150.0) == height(t, 1234.5, 6789.0, 200.0));
}

// Without per-octave offsets every octave would be zero on this grid, because
// lacunarity 2 nests each lattice inside the next.
TEST_CASE("terrain: no forced zeros on the base wavelength grid", "[terrain]") {
    const lm::TerrainConfig t = terrain_config(1, 25600.0, 1500.0, 8, 2.0, 0.5);
    for (int b = 0; b < 3; ++b) {
        for (int a = 0; a < 3; ++a) {
            CHECK(height(t, 25600.0 * a, 25600.0 * b, 100.0) != 0.0);
        }
    }
}

TEST_CASE("terrain: a base wavelength below 2 dx gives a flat map", "[terrain]") {
    const lm::TerrainConfig t = terrain_config(1, 100.0, 1500.0, 4, 2.0, 0.5);
    CHECK(height(t, 12.3, 45.6, 100.0) == 0.0);
}

TEST_CASE("terrain: invalid arguments are rejected", "[terrain]") {
    const lm::TerrainConfig good = terrain_config(1, 800.0, 100.0, 4, 2.0, 0.5);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto rejects = [](const lm::TerrainConfig& t) {
        CHECK_THROWS_AS(lm::fbm_octaves(t), std::invalid_argument);
    };
    rejects(terrain_config(1, 800.0, 100.0, 0, 2.0, 0.5));
    rejects(terrain_config(1, 0.0, 100.0, 4, 2.0, 0.5));
    rejects(terrain_config(1, nan, 100.0, 4, 2.0, 0.5));
    rejects(terrain_config(1, 800.0, 100.0, 4, 1.0, 0.5));
    rejects(terrain_config(1, 800.0, 100.0, 4, 2.0, 0.0));
    rejects(terrain_config(1, 800.0, 100.0, 4, 2.0, 1.5));

    const auto octaves = lm::fbm_octaves(good);
    CHECK_THROWS_AS(lm::fbm_height_m(0.0, 0.0, {}, 100.0, 10.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::fbm_height_m(0.0, 0.0, octaves, -1.0, 10.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::fbm_height_m(0.0, 0.0, octaves, nan, 10.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::fbm_height_m(0.0, 0.0, octaves, 100.0, 0.0), std::invalid_argument);
}

TEST_CASE("world_difference names the first part that differs", "[world]") {
    lm::Config config = golden_config();
    config.map = {51200.0, 32, 32};
    const lm::World base = lm::generate_world(config);

    CHECK(lm::world_difference(base, base) == std::nullopt);
    CHECK(lm::world_difference(base, lm::generate_world(config)) == std::nullopt);

    lm::World other = base;
    other.bedrock.at(3, 4) = std::nextafter(other.bedrock.at(3, 4), 1e9);
    CHECK(lm::world_difference(base, other) == "bedrock");

    other = base;
    other.sediment.at(0, 0) = 1e-9;
    CHECK(lm::world_difference(base, other) == "sediment");

    other = base;
    other.time_s = 1.0;
    CHECK(lm::world_difference(base, other) == "time");

    other = base;
    other.forcing.rain_m_per_yr += 1.0;
    CHECK(lm::world_difference(base, other) == "forcing");

    other = base;
    other.seed += 1;
    CHECK(lm::world_difference(base, other) == "seed");

    other = base;
    other.rng.next();
    CHECK(lm::world_difference(base, other) == "rng");

    // The order: with bedrock and time both different, bedrock is named.
    other = base;
    other.bedrock.at(1, 1) += 1.0;
    other.time_s = 1.0;
    CHECK(lm::world_difference(base, other) == "bedrock");

    lm::Config bigger = config;
    bigger.map = {51200.0, 16, 16};
    CHECK(lm::world_difference(base, lm::generate_world(bigger)) == "grid");
}
