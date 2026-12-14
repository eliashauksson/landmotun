#include "session/map_data.hpp"

#include <stdexcept>
#include <utility>
#include <vector>

#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"

namespace lm {
namespace {

std::string boundary_text(const BoundaryConfig& boundary) {
    return std::string("west ") + edge_kind_name(boundary.west) + ", east " +
           edge_kind_name(boundary.east) + ", south " + edge_kind_name(boundary.south) +
           ", north " + edge_kind_name(boundary.north);
}

}  // namespace

DetailSource detail_of(const MapData& map) {
    return detail_source(map.world, map.elevation, map.water->fill);
}

void show_water(MapData& map, GroundWater water) {
    // Move-assigned from new ones, which frees the memory.
    water.routing.surface = Field2D<double>();
    water.routing.donor_start = std::vector<std::uint32_t>();
    water.routing.donors = std::vector<std::uint32_t>();
    map.water = std::make_shared<const GroundWater>(std::move(water));
    map.lakes = summarise_lakes(map.water->fill);
}

void hydrology_map(MapData& map, const BoundaryConfig& boundary) {
    std::vector<Timing> timings;
    show_water(map,
               ground_water(map.elevation, boundary, map.world.forcing.rain_m_per_yr, timings));
}

MapData generate_map(const Config& config) {
    MapData map;
    map.world = generate_world(config);
    map.elevation = map.world.elevation();
    map.config_text = format_config(config, resolved_config_header());
    hydrology_map(map, config.boundary);
    return map;
}

LoadedMap load_map(const std::filesystem::path& path, const Config& panel_settings) {
    LoadedMap result;
    MapData& next = result.map;
    SnapshotSettings settings;
    bool forcing_from_panel = false;
    bool no_seed = false;
    {
        // Freed before the water is computed: it holds a second copy of the
        // fields.
        Snapshot snapshot = read_snapshot(path);
        // Snapshots allow grids that configs, and so the app, do not.
        if (snapshot.nx < 2 || snapshot.ny < 2 || snapshot.nx > 16384 || snapshot.ny > 16384) {
            throw std::runtime_error(
                path.string() + ": grid " + std::to_string(snapshot.nx) + " x " +
                std::to_string(snapshot.ny) + " is outside the app's 2..16384 cells per side");
        }
        settings = settings_from_snapshot(snapshot, panel_settings);
        // Only possible with the panel's edges, used when the stored config is
        // not: parse_config accepts no config with all four closed.
        if (settings.config.boundary == BoundaryConfig{}) {
            throw std::runtime_error(path.string() + ": " + settings.note +
                                     ". Set at least one edge in the panel to outlet, then "
                                     "load again");
        }
        // The fallback is for a version 1 file, which holds no forcing.
        LoadedWorld loaded = world_from_snapshot(snapshot, forcing_from_config(panel_settings));
        next.world = std::move(loaded.world);
        forcing_from_panel = loaded.forcing_from_fallback;
        no_seed = loaded.seed_from_fallback;
        next.config_text = std::move(snapshot.config_text);
    }
    next.elevation = next.world.elevation();
    // Any water fields in the snapshot are not read: the water follows from the
    // ground, the edges and the rain. The rain is the world's, which the stored
    // config's need not be once commands have changed it.
    hydrology_map(next, settings.config.boundary);
    result.settings = settings.config;
    const Forcing& forcing = next.world.forcing;
    result.message = "loaded " + path.string() + "\nboundary: " + boundary_text(next.water->boundary) +
                     "\nuplift " + toml_float(forcing.uplift_m_per_yr) + " m/yr, rain " +
                     toml_float(forcing.rain_m_per_yr) + " m/yr" +
                     (forcing_from_panel ? " (from the panel: the snapshot has no forcing)"
                                         : " (from the snapshot)");
    if (next.world.uplift_factor.empty()) {
        result.message +=
            "\nno uplift map (a file saved before it existed): ground that is not base level "
            "rises at the rate, the sea does not";
    }
    if (no_seed) {
        result.message += "\nno seed saved: detail uses seed 0";
    }
    if (!settings.note.empty()) {
        result.message += "\n" + settings.note;
    }
    return result;
}

Config run_config(const Config& panel_settings, const MapData& map) {
    const Field2D<double>& grid = map.world.bedrock;
    // The map's grid and record, as a snapshot of it would head them.
    Snapshot header;
    header.nx = grid.nx();
    header.ny = grid.ny();
    header.dx_m = grid.dx();
    header.config_text = map.config_text;
    Config config = panel_settings;
    config.map = settings_from_snapshot(header, panel_settings).config.map;
    config.boundary = map.water->boundary;
    return config;
}

}  // namespace lm
