#pragma once

// A map as the app shows it: a world with the record of how it was made and the
// water that follows from its ground. No SDL or GL, so that the worker thread
// (session/sim_thread.hpp) and the tests can use it.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "detail/source.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/world.hpp"

namespace lm {

// Its parts always belong together.
struct MapData {
    World world;
    Field2D<double> elevation;  // world.elevation(), what the pinned card reads
    // The record of how the world was made, written by Save and Export: the
    // resolved config from Generate, the text stored in a loaded snapshot, or,
    // once the world has been stepped, the run's config (run_config). Not the
    // panel's settings, which may have been edited since.
    std::string config_text;
    // The water of elevation, shared with whoever else needs it and never
    // changed; set in every map that has been made. Its edges (water->boundary)
    // are those of the config the map was generated from, or, after Load, of
    // the settings the snapshot gave: like config_text, not changed by editing
    // the panel. Its rain is world.forcing's. Of its routing only receiver,
    // stack, stack_cuts and max_lift_m are kept: the rest was only needed to
    // make them.
    std::shared_ptr<const GroundWater> water;
    LakeSummary lakes;  // of water->fill
};

// Why the app takes no map of nx x ny cells, or nothing. Snapshots allow grids that configs, and so
// the app, do not.
std::optional<std::string> grid_problem(int nx, int ny);

// What the map's finer ground is made from; it points into the map.
DetailSource detail_of(const MapData& map);

// Puts water on the map: sets water, with the unused parts of its routing
// freed, and lakes. water must be ground_water of map.elevation with
// map.world's rain.
void show_water(MapData& map, GroundWater water);

// Computes the map's water from map.elevation and map.world's rain, with the
// edges boundary, and shows it.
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
// [time], [erosion], [valley_floors], [hillslope] and [delta] are still the panel's.
Config run_config(const Config& panel_settings, const MapData& map);

}  // namespace lm
