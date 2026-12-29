#pragma once

// Typed run settings, as plain data, so that lm_sim can take them without
// depending on lm_io. lm::parse_config (io/config.hpp) fills them from a
// config file and checks the ranges given below. There are no defaults: the
// zeros here are not usable values, and configs/default.toml is the reference.

#include <cstdint>

#include "core/sea_level.hpp"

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

// What happens at one edge of the map (D11). Water leaves the map through an
// outlet edge, whose cells are base level. Its dry cells never rise, but sink where
// the uplift map is below 0; those under the sea move with the map (RISE,
// sim/uplift.hpp). Nothing crosses a closed edge. sim/depressions.hpp has the exact
// rules.
enum class EdgeKind { outlet, closed };

// The name used in config files.
constexpr const char* edge_kind_name(EdgeKind kind) {
    return kind == EdgeKind::outlet ? "outlet" : "closed";
}

// [boundary]: each edge is "outlet" or "closed", and at least one is an outlet:
// a fully closed map needs evaporation, which does not exist yet. West is the
// edge at i = 0, south the edge at j = 0. All closed here, which is not a
// usable value.
struct BoundaryConfig {
    EdgeKind west = EdgeKind::closed;
    EdgeKind east = EdgeKind::closed;
    EdgeKind south = EdgeKind::closed;
    EdgeKind north = EdgeKind::closed;

    bool operator==(const BoundaryConfig&) const = default;
};

// [climate]: for now only rain, the same everywhere and all year. It is the
// first form of the climate summary (D6). It is the rain a new world starts
// with; a world carries its own from then on (sim/world.hpp, Forcing).
struct ClimateConfig {
    double rain_m_per_yr = 0.0;  // depth of water per year, metres, >= 0

    bool operator==(const ClimateConfig&) const = default;
};

// [time]: how a run advances (sim/evolution.hpp).
struct TimeConfig {
    double dt_yr = 0.0;  // length of one step, years, > 0

    bool operator==(const TimeConfig&) const = default;
};

// [uplift]: the rate at which all ground that is not base level rises, the same
// everywhere. Like the rain, it is the rate a new world starts with. A negative
// rate is not allowed: which ground sinks is what the uplift map says.
//
// The other keys shape the uplift map a new world gets (sim/uplift.hpp); they are
// read by generate_world only. With sinking_share 0 nothing sinks and the two fades
// count: 0 and 0 give no fade, 1 on land and 0 on sea. With sinking_share above 0
// the map is THE BROAD PATTERN of the starting ground, with THE HOLLOWS: the last
// three count and the fades do not.
struct UpliftConfig {
    double rate_m_per_yr = 0.0;   // metres per year, >= 0
    double fade_inland_m = 0.0;   // the map is 1 this far inland of the coast and beyond, >= 0
    double fade_offshore_m = 0.0; // and 0 this far out to sea and beyond, >= 0
    double sinking_share = 0.0;   // the fastest sinking over the rate, no unit, 0..1
    double smoothing_m = 0.0;     // how broad the pattern is, metres, >= 0
    double full_rise_height_m = 0.0;    // smoothed ground this high rises at the rate, metres, > 0
    double full_sinking_depth_m = 0.0;  // and this far below the sea sinks fastest, metres, > 0

    // Whether THE BROAD PATTERN makes the map, and not the fade.
    bool sinks() const { return sinking_share > 0.0; }

    bool operator==(const UpliftConfig&) const = default;
};

// The largest [erosion] g. Convergence is not proven (PASSES, sim/erosion.hpp).
inline constexpr double max_deposition_g = 10.0;
// [erosion] gravel_scale_m: the least that is not taken for 0, and the largest.
inline constexpr double min_gravel_scale_m = 0.01;
inline constexpr double max_gravel_scale_m = 100.0;

// [erosion]: the stream power law E = k * A^m * S^n with deposition
// (sim/erosion.hpp), with A the drainage area in m^2 and S the slope. k and g are
// bedrock's; k_sediment and g_sediment are sediment's. These describe the ground, not what
// drives the world, so they are not saved as forcing: a run takes them from its
// config.
struct ErosionConfig {
    // E = k * A^m * S^n. E is in m/yr, A in m^2 and S (a slope) has no unit, so
    // k is in m^(1 - 2m) per year whatever n is. For m = 0.5 that is 1/yr.
    double k = 0.0;  // >= 0; bedrock's. Erosion is off if this and k_sediment are 0
    double m = 0.0;  // area exponent, 0..2
    // Slope exponent, 0.5..4. It starts at 0, which every range check refuses, so
    // that a config built in code without it fails loudly. n = 1 uses a direct
    // formula, any other n a Newton iteration (sim/erosion.hpp).
    double n = 0.0;
    // Deposition coefficient where bedrock is eroded, no unit,
    // 0..max_deposition_g; deposition is off if this and g_sediment are 0. With river
    // cells, what the hillsides hand them is part of the load (sim/channels.hpp).
    double g = 0.0;
    // Sediment's k (>= 0, the unit of k) and g (0..max_deposition_g). They start
    // at -1, which every range check refuses, as n does.
    double k_sediment = -1.0;
    double g_sediment = -1.0;
    // The drainage area in m^2, finite and >= 0, from which a dry cell is a river
    // cell, where only the river law acts; on the others only creep and landslides
    // do (sim/channels.hpp). 0 is off: all act on every dry cell. It starts at -1 as
    // k_sediment does.
    double channel_area_m2 = -1.0;
    // H* in m, 0..max_gravel_scale_m: the thickness of the gravel on a river's bed at
    // which 1/e of the stream power gets through to the rock (THE GRAVEL COVER,
    // sim/gravel.hpp). Below min_gravel_scale_m it counts as 0: rock is cut only once all
    // sediment is gone. Only a step that carries THE LOAD (sim/channels.hpp) has such a
    // cover; in any other the scale does nothing. It starts at -1 as k_sediment does.
    double gravel_scale_m = -1.0;

    bool operator==(const ErosionConfig&) const = default;
    bool deposits() const { return g > 0.0 || g_sediment > 0.0; }
    // Whether a step carries THE LOAD (sim/channels.hpp).
    bool carries_load() const {
        return (k > 0.0 || k_sediment > 0.0) && channel_area_m2 > 0.0 && deposits();
    }
    bool keeps_gravel() const { return gravel_scale_m >= min_gravel_scale_m; }
};

// The largest [valley_floors] rate and belt.
inline constexpr double max_floor_rate_per_yr = 1e-6;
inline constexpr double max_belt_depths = 5000.0;  // ten times theory's 500 (meanders); a step
                                                   // looks at every cell under every floor

// [valley_floors]: how rivers widen the floors of their valleys (VALLEY FLOORS,
// sim/floors.hpp). Like [erosion], a run takes it from its config.
struct ValleyFloorConfig {
    // The rock that a river can move sideways, m^2 a year for each metre of valley and each m^2
    // of drainage area, in soft and in hard rock. 0..max_floor_rate_per_yr, both 0 (off) or
    // both above 0. Only a step that carries THE LOAD (sim/channels.hpp) has floors; in any
    // other the rates do nothing.
    double soft_rate_per_yr = 0.0;
    double hard_rate_per_yr = 0.0;
    // How wide a floor gets on open ground, in depths of the full river, above 0, at most
    // max_belt_depths. It starts at 0, which is refused where the rates are above 0.
    double belt_depths = 0.0;

    bool operator==(const ValleyFloorConfig&) const = default;
    bool on() const { return soft_rate_per_yr > 0.0; }
};

// [hillslope]: soil creep as linear diffusion (sim/diffusion.hpp). Like
// [erosion], it describes the ground, not the forcing, so a run takes it from
// its config.
struct HillslopeConfig {
    double diffusivity_m2_per_yr = 0.0;  // D, m^2 per year, >= 0; 0 switches diffusion off

    bool operator==(const HillslopeConfig&) const = default;
};

inline constexpr double min_delta_slope = 1e-6;
inline constexpr double max_topset_slope = 1.0;

// [delta]: the shape of what the sea keeps (sim/deltas.hpp), and of the fans in lakes.
// Like [erosion], a run takes it from its config.
struct DeltaConfig {
    // Slopes, no unit, min_delta_slope up to the limits below.
    double topset_slope = 0.0;   // of the top, rising inland from the shoreline
    double foreset_slope = 0.0;  // of the front, falling seaward below sea level
    // How uneven the fans are laid down, no unit, 0..max_delta_roughness: each
    // cell's offset is within roughness * topset_slope * dx (ROUGHNESS,
    // sim/fan.hpp). 0 gives smooth cones.
    double roughness = 0.0;
    // The share of what reaches a river mouth that the sea keeps, no unit, 0..1; the
    // rest leaves the map (THE SHARE, sim/deltas.hpp), but for what marshes take of it on
    // ground that sinks (sim/marshes.hpp).
    double kept_share = 1.0;
    // The topset slope of the fans that rivers build into lakes, no unit,
    // 0..max_topset_slope; their front takes foreset_slope (FANS, sim/lakes.hpp). Below
    // min_delta_slope it counts as 0: lakes fill level. Only a step that carries THE LOAD
    // (sim/channels.hpp) has such fans; in any other lakes fill level at any slope.
    double lake_topset_slope = 0.0;

    bool operator==(const DeltaConfig&) const = default;
    bool lake_fans() const { return lake_topset_slope >= min_delta_slope; }
};

inline constexpr double max_foreset_slope = 10.0;
inline constexpr double max_delta_roughness = 10.0;

// [landslides]: the steepest slopes (height over distance, no unit) that
// sediment, soft rock and hard rock stand at (sim/landslides.hpp). Like
// [erosion], a run takes them from its config. Each is 0..max_landslide_slope.
struct LandslideConfig {
    double sediment_slope = 0.0;  // 0: no landslides at all
    // A rock slope below sediment_slope counts as sediment_slope.
    double soft_rock_slope = 0.0;
    double hard_rock_slope = 0.0;

    bool operator==(const LandslideConfig&) const = default;
    bool on() const { return sediment_slope != 0.0; }
};

inline constexpr double max_landslide_slope = 100.0;

// [geology]: layers of hard and soft bedrock (sim/geology.hpp), read by
// generate_world only: a world carries its own from then on.
struct GeologyConfig {
    double layer_thickness_m = 0.0;  // of one layer bin, metres, > 0
    double hard_fraction = 0.0;      // the share of bins that are hard, 0..1; 0: uniform rock
    double hard_k_factor = 0.0;      // hard rock's k over bedrock's k, above 0, at most 1
    double dip_deg = 0.0;            // the layers' tilt from level, 0..max_dip_deg
    double dip_direction_deg = 0.0;  // compass bearing they dip towards, 0..360
    double fold_amplitude_m = 0.0;   // of the noise that bends them, metres, >= 0
    double fold_wavelength_m = 0.0;  // of that noise, metres, > 0

    bool operator==(const GeologyConfig&) const = default;
};

inline constexpr double max_dip_deg = 89.0;

// The configs of the processes a step runs. Like each of its parts, it belongs
// to a run, not to the world.
struct Processes {
    ErosionConfig erosion;
    HillslopeConfig hillslope;
    DeltaConfig delta;
    LandslideConfig landslides;
    ValleyFloorConfig floors{};  // off where a list of processes leaves it out
};

struct Config {
    MapConfig map;
    TerrainConfig terrain;
    BoundaryConfig boundary;
    ClimateConfig climate;
    TimeConfig time;
    UpliftConfig uplift;
    SeaCurve sea;  // [sea], what a new world starts with (core/sea_level.hpp)
    ErosionConfig erosion;
    ValleyFloorConfig floors;
    HillslopeConfig hillslope;
    DeltaConfig delta;
    LandslideConfig landslides;
    GeologyConfig geology;

    bool operator==(const Config&) const = default;
    Processes processes() const { return {erosion, hillslope, delta, landslides, floors}; }
};

}  // namespace lm
