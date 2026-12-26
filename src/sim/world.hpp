#pragma once

// The simulation state: the two terrain layers, the uplift map, the rock
// layers, the curve of the sea, the forcing, the time, the random generator and the seed.

#include <cstdint>
#include <optional>
#include <string>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/rng.hpp"
#include "core/sea_level.hpp"
#include "core/snapshot.hpp"
#include "sim/geology.hpp"

namespace lm {

// What drives a world from outside, the same everywhere. It is part of the
// state, and saved with it (D14), because commands change it during a run
// (sim/commands.hpp). The config's [uplift] and [climate] give only the values
// a new world starts with.
struct Forcing {
    double uplift_m_per_yr = 0.0;  // rise of ground that is not base level, >= 0
    double rain_m_per_yr = 0.0;    // depth of water per year, >= 0

    bool operator==(const Forcing&) const = default;
};

// Throws std::invalid_argument unless both rates are finite and at least 0.
void check_forcing(const Forcing& forcing);

// The forcing a new world of this config starts with.
Forcing forcing_from_config(const Config& config);

// The names of the forcing among a snapshot's scalars.
inline constexpr const char* uplift_scalar_name = "uplift_m_per_yr";
inline constexpr const char* rain_scalar_name = "rain_m_per_yr";

// The name of the uplift map among a snapshot's fields.
inline constexpr const char* uplift_factor_name = "uplift_factor";

// The names of the valley floors' two fields in a snapshot, which has both or neither.
inline constexpr const char* floor_width_name = "floor_width_m";
inline constexpr const char* river_cut_name = "river_cut_m_per_yr";

// The names of the rock layers (sim/geology.hpp) in a snapshot: one field and
// the scalars. A snapshot has all of them or none.
inline constexpr const char* geology_offset_name = "geology_offset_m";
inline constexpr const char* geology_salt_name = "geology_salt";
inline constexpr const char* geology_thickness_name = "geology_layer_thickness_m";
inline constexpr const char* geology_hard_fraction_name = "geology_hard_fraction";
inline constexpr const char* geology_hard_k_factor_name = "geology_hard_k_factor";

// The names of the curve of the sea (core/sea_level.hpp) among a snapshot's scalars. A
// snapshot has all of them if the sea moves, else none.
inline constexpr const char* sea_fall_name = "sea_fall_m";
inline constexpr const char* sea_fall_years_name = "sea_fall_yr";
inline constexpr const char* sea_rise_years_name = "sea_rise_yr";
inline constexpr const char* sea_high_years_name = "sea_high_yr";

// The names of the seed's low and high 32 bits among a snapshot's scalars: a
// double holds every whole number of 32 bits, but not of 64.
inline constexpr const char* seed_low_name = "seed_low32";
inline constexpr const char* seed_high_name = "seed_high32";

// Layered heightfield (D5). Both layers have the same grid.
struct World {
    Field2D<double> bedrock;   // top of the rock, metres
    Field2D<double> sediment;  // thickness of loose material on the rock, metres, >= 0
    // The uplift map (sim/uplift.hpp), each value in [-1, 1], on the same grid,
    // or empty: the world of a snapshot saved before S31, which rises by M3's
    // rule (every cell that is not base level, at the forcing's rate).
    Field2D<double> uplift_factor;
    // The width of the valley floor each cell belongs to, metres, >= 0, 0 for none, and how
    // fast its river cuts down, m per year, a running mean (VALLEY FLOORS, sim/floors.hpp), on
    // the same grid. Both empty until a step with floors: every river then starts at its own
    // width.
    Field2D<double> floor_width_m;
    Field2D<double> river_cut_m_per_yr;
    // The rock layers (sim/geology.hpp); uniform rock in a world without them,
    // as in a snapshot saved before S34.
    Geology geology;
    // The curve of the sea; SeaCurve{}, a sea that stays at 0, in a world whose config moves
    // none, as in a snapshot saved before S62. No step changes it. The level at the world's
    // time, sea_level_at(sea, time_s), is the one its last step was shaped by (THE LEVEL OF
    // A STEP, sim/evolution.hpp).
    SeaCurve sea;
    Forcing forcing;
    double time_s = 0.0;  // simulation time, seconds
    // Random stream for simulation processes (none draws from it yet).
    // generate_world seeds it with make_world_rng.
    Xoshiro256ss rng{0};
    // The terrain seed the world was made with, below 2^63 as a config's. No step
    // changes it, nor does running the world on under another config. The detail
    // between the cells is drawn from it (detail/ground.hpp).
    std::uint64_t seed = 0;

    // Ground surface, bedrock + sediment, metres. Returns a new field.
    Field2D<double> elevation() const;
};

// Which part of two worlds differs, bit for bit, or nothing if they are the
// same: "grid", "bedrock", "sediment", "uplift", "floors", "geology", "sea", "time",
// "forcing", "seed" or "rng", the first in that order. A field added to World belongs here,
// and so is compared by every test and check that asks whether two worlds are equal.
std::optional<std::string> world_difference(const World& a, const World& b);

// Throws std::invalid_argument unless the valley floors' two fields are both empty, or both
// on the bedrock's grid with widths finite and at least 0 and cuts finite.
void check_floor_fields(const World& world);

// Throws std::invalid_argument unless the curve of the sea passes check_sea_curve
// (core/sea_level.hpp) and, if it moves the sea, the world's time is at least 0.
void check_sea(const World& world);

// The world's random stream at time 0 for a config seed.
//
// FROZEN DEFINITION, since saved and replayed runs depend on it:
//   Xoshiro256ss(splitmix64_mix(seed ^ 0x73696d5f726e6721))   ("sim_rng!")
//
// The seed must not be used directly: Xoshiro256ss(seed) starts from the first
// four SplitMix64(seed) outputs, which are the numbers the terrain's octave
// draws use (sim/terrain.hpp).
Xoshiro256ss make_world_rng(std::uint64_t seed);

// Initial state for a config on this bedrock: no sediment, the uplift map of that
// ground (make_uplift_factor), its rock layers (make_geology), forcing_from_config(config),
// time 0, the seed config.terrain.seed and its make_world_rng, and the config's curve of the
// sea if that moves it. Else the curve is SeaCurve{}, so that worlds with a fixed sea are
// equal whatever the other three keys of [sea] say.
// The bedrock's grid is taken as it is; the config's [map] is not compared.
World world_on_ground(const Config& config, Field2D<double> bedrock);

// Initial state for a config: world_on_ground of the fBm bedrock
// (sim/terrain.hpp).
World generate_world(const Config& config);

// The whole state as a snapshot, with fields "bedrock", "sediment" and, if the
// world has them, "uplift_factor", the two of the valley floors and the rock layers (names
// above), and the forcing, the seed and, if the sea moves, its curve as scalars; the
// snapshot's least_version is then 3 (VERSION 3, io/snapshot.hpp). config_text is stored as
// a record (lm::format_config gives suitable text); the program version is this build's.
// Both layers must be on the same grid, the world must pass check_forcing and check_sea, and
// the seed must be below 2^63, else std::invalid_argument.
Snapshot to_snapshot(const World& world, std::string config_text);

struct LoadedWorld {
    World world;
    // The snapshot held no forcing, so world.forcing is the fallback.
    bool forcing_from_fallback = false;
    // The snapshot held no seed (a file saved before S46), so world.seed is 0.
    bool seed_from_fallback = false;
};

// The state saved in a snapshot. Needs the fields "bedrock" and "sediment", on
// the snapshot's grid; "uplift_factor" is read if there is one (finite values
// in [-1, 1], else std::invalid_argument) and else left empty; the valley floors' two fields
// are read if both are there, are left empty if neither is, and are std::invalid_argument for
// one alone or for values check_floor_fields refuses; the rock layers are read if all their
// names are there, are uniform rock if none is, and are std::invalid_argument for only some or for values check_geology refuses (or a
// salt that is not a 32-bit integer); the sea's curve is read if its four scalars are there, is
// SeaCurve{} if none is, and is std::invalid_argument for only some, for values
// check_sea_curve refuses, for a fall of 0 and for a time below 0; other fields and scalars
// are ignored.
// config_text is not read.
//
// The forcing is the two scalars. A snapshot with neither, as every version 1
// file is, says nothing about its forcing: the world gets fallback_forcing and
// forcing_from_fallback is set, so that the caller can say so. One without the
// other is an error. Throws std::invalid_argument, also for a forcing, saved or
// fallback, that fails check_forcing (the fallback only when it is used).
//
// The seed is two scalars too, both whole numbers of 32 bits and the high one
// below 2^31. A snapshot with neither gets seed 0 and seed_from_fallback; one
// without the other, or another value, is std::invalid_argument.
LoadedWorld world_from_snapshot(const Snapshot& snapshot, const Forcing& fallback_forcing);

// Throws std::runtime_error if the world's sea moves: until S63 everything that draws takes
// the sea to be at 0. S63 removes this.
void refuse_moving_sea(const World& world);

}  // namespace lm
