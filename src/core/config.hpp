#pragma once

// Typed run settings, as plain data, so that lm_sim can take them without
// depending on lm_io. lm::parse_config (io/config.hpp) fills them from a
// config file and checks the ranges given below. There are no defaults: the
// zeros here are not usable values, and configs/default.toml is the reference.

#include <cstdint>

namespace lm {

// [map]. Cells are square.
struct MapConfig {
    double width_m = 0.0;  // west-east extent, metres, > 0
    int nx = 0;            // cells west-east, 2..16384
    int ny = 0;            // cells south-north, 2..16384; the map is ny * dx_m() tall

    double dx_m() const { return width_m / static_cast<double>(nx); }  // cell size, metres

    bool operator==(const MapConfig&) const = default;
};

// [terrain]: fBm parameters for the terrain generator.
struct TerrainConfig {
    std::uint64_t seed = 0;          // 0..2^63-1, the range of a TOML integer
    double base_wavelength_m = 0.0;  // wavelength of the first, largest octave, metres, > 0
    double relief_m = 0.0;           // bound on |height|, metres, >= 0 (sim/terrain.hpp)
    int octaves = 0;                 // 1..32
    double lacunarity = 0.0;         // wavelength ratio between successive octaves, > 1
    double gain = 0.0;               // amplitude ratio between successive octaves, (0, 1]

    bool operator==(const TerrainConfig&) const = default;
};

struct Config {
    MapConfig map;
    TerrainConfig terrain;

    bool operator==(const Config&) const = default;
};

}  // namespace lm
