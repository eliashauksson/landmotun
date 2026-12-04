#pragma once

// A map as the app shows it: a world with the record of how it was made and the
// water that follows from its ground. No SDL or GL, so that the worker thread
// (session/sim_thread.hpp) and the tests can use it.

#include <cstdint>
#include <filesystem>
#include <string>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/world.hpp"

namespace lm {

// Its parts always belong together.
struct MapData {
    World world;
    Field2D<double> elevation;  // world.elevation(), what the probe reads
    // The record of how the world was made, written by Save and Export: the
    // resolved config from Generate, the text stored in a loaded snapshot, or,
    // once the world has been stepped, the run's config (run_config). Not the
    // panel's settings, which may have been edited since.
    std::string config_text;
    // The edges the water was computed with: those of the config the map was
    // generated from, or, after Load, of the settings the snapshot gave. Like
    // config_text, not changed by editing the panel. The rain it was computed
    // with is world.forcing's.
    BoundaryConfig boundary;
    DepressionFill fill;  // of elevation, with boundary
    LakeSummary lakes;    // of fill
    Field2D<std::uint32_t> receiver;  // FlowRouting::receiver, of fill
    Drainage drainage;                // of that routing, with the world's rain
};

// Puts water on the map: sets boundary, fill, lakes, receiver and drainage,
// which must be those of ground_water of map.elevation with map.world's rain.
void show_water(MapData& map, const BoundaryConfig& boundary, DepressionFill fill,
                Field2D<std::uint32_t> receiver, Drainage drainage);

// Computes the map's water from map.elevation and map.world's rain, and shows
// it. The rest of the routing (surface, donors, stack) is only needed for the
// drainage and is not kept.
void hydrology_map(MapData& map, const BoundaryConfig& boundary);

// The same world and config text as `lmcli generate`, with its water computed.
// config must pass check_config.
MapData generate_map(const Config& config);

struct LoadedMap {
    MapData map;
    Config settings;      // what the panel should now show
    std::string message;  // what was loaded, and what to know about it
};

// The map of a snapshot file, with its water computed. panel_settings fill in
// what the snapshot's stored config cannot give (lm::settings_from_snapshot),
// and its forcing if the file holds none. Throws, among others, SnapshotError,
// and std::runtime_error for a grid outside 2..16384 cells per side or settings
// without an outlet edge.
LoadedMap load_map(const std::filesystem::path& path, const Config& panel_settings);

// The config of a run on this map: the panel's settings, with [map] and
// [boundary] replaced by the map's, so that `lmcli run --from` accepts a
// snapshot saved during the run. [map] is the one lm::settings_from_snapshot
// would give for the map's grid and config text. The result is not checked:
// [time], [erosion] and [hillslope] are still the panel's.
Config run_config(const Config& panel_settings, const MapData& map);

}  // namespace lm
