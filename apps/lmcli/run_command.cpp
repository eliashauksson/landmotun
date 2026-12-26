#include "run_command.hpp"

#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

#include "core/field2d.hpp"
#include "core/sea_level.hpp"
#include "core/units.hpp"
#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "report.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/terrain.hpp"
#include "sim/world.hpp"

namespace lmcli {

namespace {

namespace fs = std::filesystem;

// The world of a snapshot, to run on with this config. Prints what the config
// and the snapshot disagree about.
lm::LoadedWorld load_run_world(const fs::path& path, const lm::Config& config) {
    const lm::Snapshot snapshot = lm::read_snapshot(path);
    if (snapshot.nx != config.map.nx || snapshot.ny != config.map.ny ||
        snapshot.dx_m != config.map.dx_m()) {
        throw std::runtime_error(
            path.string() + ": its grid, " + std::to_string(snapshot.nx) + " x " +
            std::to_string(snapshot.ny) + " cells of " + lm::toml_float(snapshot.dx_m) +
            " m, differs from the config's [map], " + std::to_string(config.map.nx) + " x " +
            std::to_string(config.map.ny) + " cells of " + lm::toml_float(config.map.dx_m()) +
            " m");
    }
    lm::LoadedWorld loaded =
        lm::world_from_snapshot(snapshot, lm::forcing_from_config(config));
    if (loaded.seed_from_fallback) {
        std::cout << "note: no seed saved in the snapshot: detail uses seed 0\n";
    }
    // The edges decide which cells are base level, and a snapshot records them
    // only in its config text.
    try {
        const lm::Config stored =
            lm::parse_stored_config(snapshot.config_text, "stored config", config);
        if (stored.boundary != config.boundary) {
            std::cerr << "lmcli: warning: the config's [boundary] differs from the one stored "
                         "in the snapshot; the config's is used\n";
        }
    } catch (const lm::ConfigError& error) {
        std::cout << "note: [boundary] not compared with the snapshot's: its stored config "
                     "does not parse ("
                  << error.what() << ")\n";
    }
    return loaded;
}

// One line of `run`'s forcing report.
void print_forcing(const char* name, double value, double config_value, bool from_snapshot,
                   bool from_fallback) {
    std::cout << "  " << std::left << std::setw(17) << name << std::right
              << lm::toml_float(value);
    if (!from_snapshot) {
        std::cout << "  (from the config)\n";
    } else if (from_fallback) {
        std::cout << "  (from the config: the snapshot has no forcing)\n";
    } else {
        std::cout << "  (from the snapshot";
        if (value != config_value) {
            std::cout << "; the config's " << lm::toml_float(config_value) << " is not used";
        }
        std::cout << ")\n";
    }
}

// Writes the world; with `routing`, with the water of its ground too. False if
// that water's ledger does not balance.
bool save_run(const lm::World& world, const lm::Config& config, const fs::path& path,
              bool routing) {
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path());
    }
    lm::Snapshot snapshot =
        lm::to_snapshot(world, lm::format_config(config, lm::resolved_config_header()));
    bool water_balanced = true;
    if (routing) {
        const lm::Field2D<double> z = world.elevation();
        std::vector<lm::Timing> timings;
        const lm::GroundWater water =
            lm::ground_water(z, config.boundary, lm::sea_level_at(world.sea, world.time_s),
                             world.forcing.rain_m_per_yr, timings);
        water_balanced = water_balances(water.drainage);
        add_water_fields(snapshot, water.fill, water.routing, water.drainage, true);
    }
    lm::write_snapshot(path, snapshot);
    return water_balanced;
}

void print_landslides(const lm::LandslideConfig& slopes, const lm::RunResult& result) {
    if (!slopes.on()) {
        std::cout << "landslides: off\n";
        return;
    }
    std::cout << "landslides: slopes " << lm::toml_float(slopes.sediment_slope) << " sediment, "
              << lm::toml_float(slopes.soft_rock_slope) << " soft rock, "
              << lm::toml_float(slopes.hard_rock_slope) << " hard rock\n";
    if (result.steps > 0) {
        std::cout << std::setprecision(15) << "  cut " << result.slide_cut_m3.value()
                  << " m3, deposited " << result.slide_deposited_m3.value() << " m3, to lakes "
                  << result.slide_lake_m3.value() << " m3, to the sea and edges "
                  << result.slide_out_m3.value() << " m3\n"
                  << std::setprecision(3) << "  settling sweeps per step "
                  << static_cast<double>(result.slide_sweeps) / static_cast<double>(result.steps)
                  << " on average, " << result.most_slide_sweeps
                  << " at most; cell lowerings per step "
                  << static_cast<double>(result.slid_cells) / static_cast<double>(result.steps)
                  << " on average\n";
        if (result.slide_left_over_m > 0.0) {
            std::cout << "  the sweep limit was reached: up to " << result.slide_left_over_m
                      << " m over a limit was left to later steps\n";
        }
    }
}

// Rivers and hillsides on separate cells (sim/channels.hpp), if the run had any.
void print_hand_over(const lm::ErosionConfig& erosion, const lm::RunResult& result) {
    const std::size_t dry = result.river_cells + result.hillside_cells;
    if (dry == 0) {
        return;
    }
    std::cout << "river cells: " << std::setprecision(3)
              << 100.0 * static_cast<double>(result.river_cells) / static_cast<double>(dry)
              << " % of the dry cell-steps; handed to them " << std::setprecision(15)
              << result.handed_creep_m3.value() << " m3 by creep and "
              << result.handed_debris_m3.value() << " m3 by slides; ";
    if (erosion.deposits()) {
        std::cout << "carried in the rivers' load\n";  // THE LOAD, sim/channels.hpp
    } else {
        std::cout << "lakes kept " << result.handed_lake_m3.value() << " m3 of it, "
                  << result.handed_out_m3.value() << " m3 reached the sea and edges\n";
    }
    std::cout << std::setprecision(3);
}

// The valley floors (sim/floors.hpp), if the config has them.
void print_floors(const lm::Config& config, const lm::RunResult& result) {
    const lm::ValleyFloorConfig& floors = config.floors;
    if (!floors.on()) {
        return;
    }
    std::cout << "valley floors: rates " << lm::toml_float(floors.soft_rate_per_yr)
              << " soft and " << lm::toml_float(floors.hard_rate_per_yr)
              << " hard rock per year, belt " << lm::toml_float(floors.belt_depths)
              << " depths; ";
    if (config.erosion.carries_load()) {
        const double rivers = static_cast<double>(result.river_cells);
        std::cout << std::setprecision(3)
                  << (rivers > 0.0 ? 100.0 * static_cast<double>(result.floor_cells) / rivers
                                   : 0.0)
                  << " % of the river cell-steps are a floor's\n";
    } else {
        std::cout << "not in this run, which needs river cells and g above 0\n";
    }
}

// The forcing the run started with (commands may change it), and the processes
// of the config.
void print_processes(const lm::Forcing& forcing, const lm::Config& config,
                     const lm::RunResult& result, bool from_snapshot, bool from_fallback) {
    std::cout << "forcing at the start\n";
    const lm::Forcing configured = lm::forcing_from_config(config);
    print_forcing(lm::uplift_scalar_name, forcing.uplift_m_per_yr, configured.uplift_m_per_yr,
                  from_snapshot, from_fallback);
    print_forcing(lm::rain_scalar_name, forcing.rain_m_per_yr, configured.rain_m_per_yr,
                  from_snapshot, from_fallback);
    std::cout << "erosion: k " << lm::toml_float(config.erosion.k) << ", m "
              << lm::toml_float(config.erosion.m) << ", n " << lm::toml_float(config.erosion.n)
              << ", g " << lm::toml_float(config.erosion.g) << ", k_sediment "
              << lm::toml_float(config.erosion.k_sediment) << ", g_sediment "
              << lm::toml_float(config.erosion.g_sediment) << ", channel_area_m2 "
              << lm::toml_float(config.erosion.channel_area_m2) << "; " << result.eroded_cells
              << " cell-steps eroded, " << result.deposited_cells << " raised, "
              << result.clamped_cells << " clamped\n";
    if (config.erosion.deposits() && result.passes > 0) {
        std::cout << "  deposition: " << std::setprecision(15) << "eroded "
                  << result.eroded_m3.value() << " m3, deposited " << result.deposited_m3.value()
                  << " m3; passes per step " << std::setprecision(3)
                  << static_cast<double>(result.passes) / static_cast<double>(result.steps)
                  << " on average, " << result.most_passes << " at most; lowest flux "
                  << result.lowest_flux_m << " m\n";
    }
    const bool covered = config.erosion.keeps_gravel() && config.erosion.carries_load();
    if (config.erosion.keeps_gravel()) {
        std::cout << "  gravel on river beds: scale "
                  << lm::toml_float(config.erosion.gravel_scale_m) << " m; ";
        if (covered) {
            std::cout << result.iterations << " Newton iterations, " << result.unconverged_cells
                      << " not converged\n";
        } else {
            std::cout << "not in this run, which needs river cells and g above 0\n";
        }
    }
    if (config.erosion.n != 1.0 && !covered) {
        std::cout << "  slope exponent solver: " << result.iterations << " Newton iterations, "
                  << result.bisected_cells << " cell-steps bisected, "
                  << result.unconverged_cells << " not converged\n";
    }
    std::cout << "hillslope: diffusivity "
              << lm::toml_float(config.hillslope.diffusivity_m2_per_yr) << " m2/yr";
    if (result.steps > 0) {
        std::cout << "; substeps per step: " << result.substeps;
    }
    std::cout << "\ndelta: topset slope " << lm::toml_float(config.delta.topset_slope)
              << ", foreset slope " << lm::toml_float(config.delta.foreset_slope)
              << ", roughness " << lm::toml_float(config.delta.roughness)
              << ", kept share " << lm::toml_float(config.delta.kept_share) << '\n';
    if (config.delta.lake_fans()) {
        std::cout << "lakes: rivers build fans of topset slope "
                  << lm::toml_float(config.delta.lake_topset_slope)
                  << (config.erosion.carries_load()
                          ? ""
                          : "; not in this run, which needs river cells and g above 0")
                  << '\n';
    }
    print_landslides(config.landslides, result);
    print_hand_over(config.erosion, result);
    print_floors(config, result);
    if (result.lake_river_m3.value() > 0.0 || result.lake_creep_m3.value() > 0.0) {
        std::cout << "lakes: kept " << std::setprecision(15) << result.lake_river_m3.value()
                  << " m3 of river sediment and " << result.lake_creep_m3.value()
                  << " m3 of creep and slides; " << result.full_lakes << " lake-steps ended full\n"
                  << std::setprecision(3);
    }
}

// The sea, if the world's moves or only the config's does.
void print_sea(const lm::World& world, const lm::Config& config, double start_s) {
    const lm::SeaCurve& sea = world.sea;
    if (sea.moves()) {
        std::cout << std::setprecision(15) << "Sea level starts at "
                  << lm::sea_level_at(sea, start_s) << " m and ends at "
                  << lm::sea_level_at(sea, world.time_s) << " m. Each cycle it falls "
                  << sea.fall_m << " m in " << sea.fall_yr << " yr, rises in " << sea.rise_yr
                  << " yr and stays high for " << sea.high_yr << " yr.\n"
                  << std::setprecision(3);
    } else if (config.sea.moves()) {
        std::cout << "The snapshot fixes sea level at 0 m. The [sea] section of the config "
                     "applies only to new worlds.\n";
    }
}

void print_rock_ledger(const lm::RunResult& result) {
    const lm::Ledger& rock = result.rock;
    std::cout << std::setprecision(15) << "rock ledger (m3)\n"
              << "  storage at the start     " << rock.storage_start.value() << '\n'
              << "  in:  uplift              " << result.uplift_m3.value() << '\n'
              << "  in:  diffusion           " << result.diffusion_in_m3.value() << '\n'
              << "  out: rivers              " << result.delivered_m3.value() << '\n'
              << "  out: diffusion           " << result.diffusion_out_m3.value() << '\n'
              << "  out: landslides          " << result.slide_out_m3.value() << '\n'
              << "  out: handed to rivers    " << result.handed_out_m3.value() << '\n'
              << "  out: sinking             " << result.sinking_m3.value() << '\n'
              << "  less: kept by deltas     " << result.delta_m3.value() << '\n'
              << "  less: kept by marshes    " << result.marsh_m3.value() << '\n'
              << "  (fans off the map edge   " << result.delta_export_m3.value() << ")\n"
              << "  (share the sea lets go   " << result.delta_bypass_m3.value() << ")\n"
              << "  (fans shut in            " << result.shut_in_fans << ")\n"
              << "  storage at the end       " << rock.storage_end.value() << '\n'
              << std::setprecision(3) << "  residual                 " << rock.residual() << '\n'
              << "  rounding limit           " << result.rock_limit_m3 << "  ("
              << (result.rock_balances() ? "OK" : "FAILED") << ")\n";
    if (result.rock_limit_m3 > 0.0) {
        std::cout << "  |residual| / limit       "
                  << std::abs(rock.residual()) / result.rock_limit_m3 << '\n';
    }
}

// How many of the commands no step of this run reaches, by the queue's own rule
// over the times the steps start at, added up as the steps add them.
std::size_t unreached(lm::CommandQueue commands, double time_s, double dt_s, std::int64_t steps) {
    lm::Forcing scratch;
    for (std::int64_t n = 0; n < steps && commands.pending() > 0; ++n) {
        commands.apply_due(scratch, time_s, dt_s);
        time_s += dt_s;
    }
    return commands.pending();
}

// The commands as given, and the forcing the run ended with.
void print_commands(const std::vector<lm::Command>& changes, const lm::Forcing& at_end) {
    if (changes.empty()) {
        return;
    }
    std::cout << std::setprecision(15);
    for (const lm::Command& change : changes) {
        const char* const name = change.kind == lm::CommandKind::set_rain
                                     ? lm::rain_scalar_name
                                     : lm::uplift_scalar_name;
        std::cout << "command: at " << change.time_s / lm::seconds_per_year << " yr, " << name
                  << " = " << change.value << '\n';
    }
    std::cout << "forcing at the end: " << lm::uplift_scalar_name << ' '
              << at_end.uplift_m_per_yr << ", " << lm::rain_scalar_name << ' '
              << at_end.rain_m_per_yr << '\n'
              << std::setprecision(3);
}

}  // namespace

lm::LoadedWorld start_world(const std::optional<fs::path>& from, const lm::Config& config) {
    if (from) {
        return load_run_world(*from, config);
    }
    lm::LoadedWorld generated;
    generated.world = lm::generate_world(config);
    return generated;
}

int cmd_run(const fs::path& config_path, const std::optional<fs::path>& from, double years,
            const fs::path& save_path, const std::vector<lm::Command>& changes,
            bool save_routing) {
    const lm::Config config = lm::load_config(config_path);
    // Both checked before any work is done.
    const std::int64_t steps = lm::whole_steps(years, config.time.dt_yr);
    const double dt_s = config.time.dt_yr * lm::seconds_per_year;
    lm::CommandQueue commands;
    for (const lm::Command& change : changes) {
        commands.push(change);
    }

    lm::LoadedWorld loaded = start_world(from, config);
    lm::World& world = loaded.world;
    // The forcing the run starts with; commands may change the world's.
    const lm::Forcing forcing = world.forcing;
    const double start_s = world.time_s;
    if (const std::size_t late = unreached(commands, start_s, dt_s, steps); late > 0) {
        std::cerr << "lmcli: error: commands left after the run's last step: " << late
                  << "; nothing saved\n";
        return 1;
    }
    const lm::RunResult result =
        lm::run(world, commands, config.boundary, config.processes(), dt_s, steps);
    if (commands.pending() > 0) {  // unreached() and run disagree about a time
        throw std::logic_error("a command was left over after the run; nothing saved");
    }
    const bool water_balanced = save_run(world, config, save_path, save_routing);

    const lm::Field2D<double>& z = world.bedrock;
    std::cout << "wrote " << save_path.string() << '\n'
              << "grid " << z.nx() << " x " << z.ny() << ", dx " << z.dx() << " m\n"
              << std::setprecision(15) << result.steps << " steps of " << config.time.dt_yr
              << " yr, from " << start_s / lm::seconds_per_year << " yr to "
              << world.time_s / lm::seconds_per_year << " yr\n";
    print_processes(forcing, config, result, from.has_value(), loaded.forcing_from_fallback);
    print_commands(changes, world.forcing);
    std::cout << "uplift map: "
              << (world.uplift_factor.empty()
                      ? "none (the snapshot has none: ground that is not base level rises at the "
                        "rate, the sea does not)\n"
                  : from ? "from the snapshot; the config's fade and pattern are not used\n"
                  : config.uplift.sinks()
                      ? "made from the config's broad pattern\n"
                      : "made from the config's fade\n");
    print_sea(world, config, start_s);
    print_rock_ledger(result);
    std::cout << "time per stage (s), all steps; fill runs beside routing and order\n";
    print_timings(result.timings);
    if (!result.rock_balances()) {
        std::cerr << "lmcli: error: the rock ledger does not balance\n";
        return 1;
    }
    if (!water_balanced) {
        std::cerr << "lmcli: error: the water ledger of the saved ground does not balance\n";
        return 1;
    }
    return 0;
}

}  // namespace lmcli
