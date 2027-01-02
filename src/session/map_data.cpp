#include "session/map_data.hpp"

#include <stdexcept>
#include <utility>
#include <vector>

#include "core/parallel.hpp"
#include "core/sea_level.hpp"
#include "detail/channels.hpp"
#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "sim/geology.hpp"

namespace lm {
namespace {

// The edges where water leaves: "west, south".
std::string open_edges(const BoundaryConfig& boundary) {
    std::string open;
    for (const auto& [name, edge] :
         {std::pair{"west", boundary.west}, std::pair{"east", boundary.east},
          std::pair{"south", boundary.south}, std::pair{"north", boundary.north}}) {
        if (edge == EdgeKind::outlet) {
            open += (open.empty() ? "" : ", ") + std::string(name);
        }
    }
    return open;
}

}  // namespace

std::optional<std::string> grid_problem(int nx, int ny) {
    if (nx >= 2 && ny >= 2 && nx <= 16384 && ny <= 16384) {
        return std::nullopt;
    }
    return "grid " + std::to_string(nx) + " x " + std::to_string(ny) +
           " is outside the app's 2..16384 cells per side";
}

DetailSource detail_of(const MapData& map) {
    return detail_source(map.world, map.elevation, *map.water);
}

MapTexels texels_of(const MapData& map, bool same_uplift) {
    const Field2D<double> none;
    Field2D<double> k_factor;
    Field2D<double> gravel;
    parallel_invoke([&] { k_factor = rock_k_factor(map.world.bedrock, map.world.geology); },
                    [&] { gravel = cell_gravels(detail_of(map)); });
    MapTexels texels = map_texels(
        map.elevation, map.water->fill, map.water->drainage.area_m2, map.water->routing.receiver,
        same_uplift ? none : map.world.uplift_factor, map.world.sediment, k_factor,
        map.water->discharge_per_m2(), gravel, lowest_sea_level(map.world.sea));
    texels.same_uplift = same_uplift;
    return texels;
}

void hydrology_map(MapData& map, const BoundaryConfig& boundary) {
    std::vector<Timing> timings;
    GroundWater water = water_of(map.world, map.elevation, boundary, timings);
    // Move-assigned from new ones, which frees the memory.
    water.routing.surface = Field2D<double>();
    water.routing.donor_start = std::vector<std::uint32_t>();
    water.routing.donors = std::vector<std::uint32_t>();
    map.water = std::make_shared<const GroundWater>(std::move(water));
    map.lakes = summarise_lakes(map.water->fill);
}

MapData generate_map(const Config& config) {
    MapData map;
    map.world = generate_world(config);
    map.elevation = map.world.elevation();
    map.config_text = format_config(config, resolved_config_header());
    hydrology_map(map, config.boundary);
    return map;
}

LoadedMap load_map(const std::filesystem::path& path, const Config& app_settings) {
    LoadedMap result;
    MapData& next = result.map;
    SnapshotSettings settings;
    bool forcing_from_app = false;
    bool no_seed = false;
    {
        // Freed before the water is computed: it holds a second copy of the
        // fields.
        Snapshot snapshot = read_snapshot(path);
        if (const auto problem = grid_problem(snapshot.nx, snapshot.ny)) {
            throw std::runtime_error(path.string() + ": " + *problem);
        }
        settings = settings_from_snapshot(snapshot, app_settings);
        settings.note = with_names(settings.note);
        // Only possible with the app's edges, used when the stored config is
        // not: parse_config accepts no config with all four closed.
        if (settings.config.boundary == BoundaryConfig{}) {
            throw std::runtime_error(path.string() + ": " + settings.note +
                                     ". At least one edge has to let water leave");
        }
        // The fallback is for a version 1 file, which holds no forcing.
        LoadedWorld loaded = world_from_snapshot(snapshot, forcing_from_config(app_settings));
        next.world = std::move(loaded.world);
        forcing_from_app = loaded.forcing_from_fallback;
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
    result.message = "opened " + path.string() +
                     "\nedges where water leaves: " + open_edges(next.water->boundary) +
                     "\nuplift " + toml_float(forcing.uplift_m_per_yr) + " m/yr, rain " +
                     toml_float(forcing.rain_m_per_yr) + " m/yr" +
                     (forcing_from_app ? " (the saved world has neither value, so both come from "
                                           "the start of the previous world)"
                                         : " (from the saved world)");
    if (next.world.uplift_factor.empty()) {
        result.message +=
            "\nThis older saved world has no uplift map. Land rises at the full rate. Sea and "
            "outlet cells stay fixed.";
    }
    if (no_seed) {
        result.message += "\nNo seed was saved. Detail between cells uses seed 0.";
    }
    if (!settings.note.empty()) {
        result.message += "\n" + settings.note;
    }
    return result;
}

Config run_config(const Config& app_settings, const MapData& map) {
    const Field2D<double>& grid = map.world.bedrock;
    // The map's grid and record, as a snapshot of it would head them.
    Snapshot header;
    header.nx = grid.nx();
    header.ny = grid.ny();
    header.dx_m = grid.dx();
    header.config_text = map.config_text;
    Config config = app_settings;
    config.map = settings_from_snapshot(header, app_settings).config.map;
    config.boundary = map.water->boundary;
    return config;
}

}  // namespace lm
