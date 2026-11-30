#pragma once

// The simulation state: for now the two terrain layers, the time and the
// random generator.

#include <cstdint>
#include <string>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/rng.hpp"
#include "core/snapshot.hpp"

namespace lm {

// Layered heightfield (D5). Both fields have the same grid.
struct World {
    Field2D<double> bedrock;   // top of the rock, metres
    Field2D<double> sediment;  // thickness of loose material on the rock, metres, >= 0
    double time_s = 0.0;       // simulation time, seconds
    // Random stream for simulation processes (none draws from it yet).
    // generate_world seeds it with make_world_rng.
    Xoshiro256ss rng{0};

    // Ground surface, bedrock + sediment, metres. Returns a new field.
    Field2D<double> elevation() const;
};

// The world's random stream at time 0 for a config seed.
//
// FROZEN DEFINITION, since saved and replayed runs depend on it:
//   Xoshiro256ss(splitmix64_mix(seed ^ 0x73696d5f726e6721))   ("sim_rng!")
//
// The seed must not be used directly: Xoshiro256ss(seed) starts from the first
// four SplitMix64(seed) outputs, which are the numbers the terrain's octave
// draws use (sim/terrain.hpp).
Xoshiro256ss make_world_rng(std::uint64_t seed);

// Initial state for a config: fBm bedrock (sim/terrain.hpp), no sediment,
// time 0, and make_world_rng(config.terrain.seed).
World generate_world(const Config& config);

// The whole state as a snapshot, with fields "bedrock" and "sediment".
// config_text is stored as a record (lm::format_config gives suitable text);
// the program version is this build's. Both layers must be on the same grid,
// else std::invalid_argument.
Snapshot to_snapshot(const World& world, std::string config_text);

// The state saved in a snapshot. Needs the fields "bedrock" and "sediment", on
// the snapshot's grid; other fields are ignored. config_text is not read.
// Throws std::invalid_argument.
World world_from_snapshot(const Snapshot& snapshot);

}  // namespace lm
