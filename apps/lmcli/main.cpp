#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

#include "core/field2d.hpp"
#include "core/hash.hpp"
#include "core/timer.hpp"
#include "core/units.hpp"
#include "core/version.hpp"
#include "io/config.hpp"
#include "io/pgm16.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/hillshade.hpp"
#include "sim/noise.hpp"
#include "sim/terrain.hpp"
#include "sim/world.hpp"

namespace {

namespace fs = std::filesystem;

void print_usage(std::ostream& out) {
    out << "usage: lmcli <command> [args]\n"
           "\n"
           "commands:\n"
           "  --version         print version and git hash\n"
           "  --help            show this help\n"
           "  test-image <dir>  write gradient.png and pattern.pgm (+ pattern.toml) to <dir>\n"
           "  noise-image <dir> [--seed N]\n"
           "                    write noise.png, one octave of gradient noise (seed 1)\n"
           "  generate <config> --out <dir> [--save]\n"
           "                    generate terrain and write bedrock.pgm (+ bedrock.toml),\n"
           "                    hillshade.png, colour.png and config.toml to <dir>;\n"
           "                    --save adds the snapshot world.lmsnap\n"
           "  route <config> [--save <file.lmsnap> [--routing]]\n"
           "                    generate terrain, route its water and print the water ledger\n"
           "                    and the time each stage took;\n"
           "                    fails if the ledger's relative residual is above 1e-12;\n"
           "                    --save writes a snapshot with drainage area, discharge and\n"
           "                    lake depth; --routing adds the filled surface, routing\n"
           "                    surface and receivers, for tools/python/check_routing.py\n"
           "  run <config> [--from <file.lmsnap>] --years N --save <file.lmsnap> [--routing]\n"
           "                    step a world N years on, in steps of [time] dt_yr (N must\n"
           "                    be a whole number of them), save it and print the rock\n"
           "                    ledger; fails if its residual is above its rounding limit.\n"
           "                    Each step uplifts, erodes (stream power, [erosion]) and\n"
           "                    lets soil creep (diffusion, [hillslope]).\n"
           "                    Without --from the world is generated from the config.\n"
           "                    With it, the snapshot's ground, time and forcing are used;\n"
           "                    [map], [boundary], [time], [erosion] and [hillslope] come\n"
           "                    from the config ([map] must match the snapshot's grid),\n"
           "                    [terrain] is not used.\n"
           "                    --routing adds route's fields, drainage and routing, for\n"
           "                    the saved ground and the world's rain\n"
           "  info <file.lmsnap>\n"
           "                    verify a snapshot's checksums and print its contents\n";
}

// 256 x 64 RGB: red rises left to right, green rises top to bottom, blue is
// constant. Lets you check orientation by eye in an image viewer.
void write_gradient(const fs::path& path) {
    constexpr int width = 256;
    constexpr int height = 64;
    std::vector<std::uint8_t> pixels;
    pixels.reserve(static_cast<std::size_t>(width) * height * 3);
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            pixels.push_back(static_cast<std::uint8_t>(col));
            pixels.push_back(static_cast<std::uint8_t>(row * 255 / (height - 1)));
            pixels.push_back(64);
        }
    }
    lm::write_png8(path, width, height, 3, pixels);
}

// 7 x 5 known pattern, checked independently by tools/python/check_pgm.py:
//   code(i, j) = 0x0100 * i + 0x11 * j,  except code(6, 4) = 0xFFFF.
// High and low bytes differ, so a byte swap or a missing north-up flip
// changes the values; odd, non-square size catches a transposition.
void write_pattern(const fs::path& path) {
    constexpr int nx = 7;
    constexpr int ny = 5;
    lm::Field2D<std::uint16_t> codes(nx, ny, 1.0);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            codes(i, j) = static_cast<std::uint16_t>(0x0100 * i + 0x11 * j);
        }
    }
    codes(nx - 1, ny - 1) = 0xFFFF;
    lm::write_pgm16(path, codes, 1.0, 0.0);
}

int cmd_test_image(const fs::path& dir) {
    fs::create_directories(dir);
    const fs::path gradient = dir / "gradient.png";
    const fs::path pattern = dir / "pattern.pgm";
    write_gradient(gradient);
    write_pattern(pattern);
    std::cout << "wrote " << gradient.string() << '\n'
              << "wrote " << pattern.string() << '\n'
              << "wrote " << lm::pgm16_sidecar_path(pattern).string() << '\n';
    return 0;
}

// One octave of gradient noise, for judging by eye: 51.2 km across at a 3200 m
// wavelength, so 16 lattice cells of 32 pixels each. Mid grey is zero; black
// and white are -/+ sqrt(2)/2, the largest values the noise can reach.
int cmd_noise_image(const fs::path& dir, std::uint64_t seed) {
    constexpr int n = 512;
    constexpr double dx_m = 100.0;
    constexpr double wavelength_m = 3200.0;
    constexpr double amplitude = std::numbers::sqrt2 / 2.0;

    lm::Field2D<double> field(n, n, dx_m);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            field(i, j) =
                lm::gradient_noise2_m(field.cell_x(i), field.cell_y(j), wavelength_m, seed);
        }
    }

    std::vector<std::uint8_t> pixels;
    pixels.reserve(field.size());
    for (int j = n - 1; j >= 0; --j) {  // north-up
        for (int i = 0; i < n; ++i) {
            const double grey = std::round(127.5 + 127.5 * field(i, j) / amplitude);
            pixels.push_back(static_cast<std::uint8_t>(std::clamp(grey, 0.0, 255.0)));
        }
    }

    fs::create_directories(dir);
    const fs::path path = dir / "noise.png";
    lm::write_png8(path, n, n, 1, pixels);

    const auto values = field.values();
    const auto [lo, hi] = std::minmax_element(values.begin(), values.end());
    double sum = 0.0;
    for (const double v : values) {
        sum += v;
    }
    std::cout << "wrote " << path.string() << " (seed " << seed << ")\n"
              << "min " << *lo << "  max " << *hi << "  mean "
              << sum / static_cast<double>(values.size()) << '\n';
    return 0;
}

int cmd_generate(const fs::path& config_path, const fs::path& dir, bool save) {
    // Load first, so a bad config creates nothing.
    const lm::Config config = lm::load_config(config_path);
    const lm::World world = lm::generate_world(config);
    const lm::Field2D<double>& z = world.bedrock;  // there is no sediment yet
    const lm::Field2D<double> shade = lm::hillshade(z);

    const std::string config_text =
        lm::format_config(config, lm::resolved_config_header());
    std::vector<fs::path> written = lm::write_exports(dir, z, shade, config_text);
    if (save) {
        const fs::path snapshot = dir / "world.lmsnap";
        lm::write_snapshot(snapshot, lm::to_snapshot(world, config_text));
        written.push_back(snapshot);
    }
    for (const fs::path& path : written) {
        std::cout << "wrote " << path.string() << '\n';
    }

    const std::vector<lm::FbmOctave> octaves = lm::fbm_octaves(config.terrain);
    const int kept = lm::fbm_kept_octaves(octaves, z.dx());
    const auto values = z.values();
    const auto [lo, hi] = std::minmax_element(values.begin(), values.end());
    double sum = 0.0;
    for (const double v : values) {
        sum += v;
    }
    std::cout << "grid " << z.nx() << " x " << z.ny() << ", dx " << z.dx() << " m, map "
              << z.width_m() / 1000.0 << " x " << z.height_m() / 1000.0 << " km\n"
              << "octaves kept " << kept << " of " << octaves.size() << '\n'
              << "elevation min " << *lo << " m  max " << *hi << " m  mean "
              << sum / static_cast<double>(values.size()) << " m\n"
              << "bedrock hash " << std::hex << std::setw(16) << std::setfill('0')
              << lm::hash_field(z) << std::dec << '\n';
    if (kept == 0) {
        std::cerr << "lmcli: warning: every octave is shorter than 2 dx; the terrain is flat\n";
    }
    return 0;
}

// The largest relative residual of a water ledger that is accepted.
constexpr double water_tolerance = 1e-12;

bool water_balances(const lm::Drainage& drainage) {
    return drainage.water.relative_residual() <= water_tolerance;
}

// The drainage and lake depth of a snapshot's ground and, with `routing`, what
// tools/python/check_routing.py also compares.
void add_water_fields(lm::Snapshot& snapshot, const lm::DepressionFill& fill,
                      const lm::FlowRouting& flow, const lm::Drainage& drainage, bool routing) {
    lm::add_drainage_fields(snapshot, drainage);
    lm::add_lake_depth_field(snapshot, fill);
    if (routing) {
        lm::add_routing_fields(snapshot, fill, flow);
    }
}

int cmd_route(const fs::path& config_path, const std::optional<fs::path>& snapshot_path,
              bool save_routing) {
    const lm::Config config = lm::load_config(config_path);

    std::vector<lm::Timing> timings;
    const auto timed = [&timings](const char* stage, auto work) {
        const lm::ScopedTimer timer(stage, timings);
        return work();
    };
    const lm::World world = timed("terrain", [&] { return lm::generate_world(config); });
    // A copy of the bedrock while there is no sediment; too short to time apart.
    const lm::Field2D<double> z = world.elevation();
    const lm::DepressionFill fill =
        timed("fill", [&] { return lm::fill_depressions(z, config.boundary); });
    const lm::FlowRouting routing = timed("routing", [&] { return lm::route_flow(z, fill); });
    const double rain = config.climate.rain_m_per_yr;
    const lm::Drainage drainage =
        timed("drainage", [&] { return lm::accumulate_drainage(routing, fill, rain); });

    if (snapshot_path) {
        const lm::ScopedTimer timer("save", timings);
        lm::Snapshot snapshot =
            lm::to_snapshot(world, lm::format_config(config, lm::resolved_config_header()));
        add_water_fields(snapshot, fill, routing, drainage, save_routing);
        if (!snapshot_path->parent_path().empty()) {
            fs::create_directories(snapshot_path->parent_path());
        }
        lm::write_snapshot(*snapshot_path, snapshot);
        std::cout << "wrote " << snapshot_path->string() << '\n';
    }

    const auto area = drainage.area_m2.values();
    const auto discharge = drainage.discharge_m3_s.values();
    const double largest_area_m2 = *std::max_element(area.begin(), area.end());
    const double largest_discharge = *std::max_element(discharge.begin(), discharge.end());
    const lm::Ledger& water = drainage.water;
    const bool balanced = water_balances(drainage);

    std::cout << "grid " << z.nx() << " x " << z.ny() << ", dx " << z.dx() << " m, map "
              << z.width_m() / 1000.0 << " x " << z.height_m() / 1000.0 << " km\n"
              << "rain " << rain << " m/yr = " << rain / lm::seconds_per_year << " m/s\n"
              << "largest routing lift " << routing.max_lift_m * 1000.0 << " mm\n"
              << std::setprecision(15) << "water ledger, steady state (m3/s)\n"
              << "  in:  rain on the map     " << water.inputs.value() << '\n'
              << "  out: to the sea          " << drainage.to_sea_m3_s << '\n'
              << "  out: at outlet edges     " << drainage.off_edges_m3_s << '\n'
              << "  out: total               " << water.outputs.value() << '\n'
              << "  change in storage        "
              << water.storage_end.value() - water.storage_start.value() << '\n'
              << std::setprecision(3) << "  residual                 " << water.residual()
              << '\n'
              << "  relative residual        " << water.relative_residual() << "  ("
              << (balanced ? "OK" : "FAILED") << ", limit " << water_tolerance << ")\n"
              << std::setprecision(6) << "largest drainage area " << largest_area_m2 / 1e6
              << " km2\n"
              << "largest discharge " << largest_discharge << " m3/s\n"
              << "time per stage (s)\n"
              << std::fixed << std::setprecision(3);
    for (const lm::Timing& timing : timings) {
        std::cout << "  " << std::left << std::setw(10) << timing.name << std::right
                  << timing.seconds << '\n';
    }
    if (!balanced) {
        std::cerr << "lmcli: error: the water ledger does not balance\n";
        return 1;
    }
    return 0;
}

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
    // The edges decide which cells are base level, and a snapshot records them
    // only in its config text.
    try {
        const lm::Config stored = lm::parse_config(snapshot.config_text, "stored config");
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

// The world as a snapshot; with `routing`, with the water of its ground too, and
// water_balanced says whether that water's ledger balances.
lm::Snapshot run_snapshot(const lm::World& world, const lm::Config& config, bool routing,
                          bool& water_balanced) {
    lm::Snapshot snapshot =
        lm::to_snapshot(world, lm::format_config(config, lm::resolved_config_header()));
    if (routing) {
        const lm::Field2D<double> z = world.elevation();
        const lm::DepressionFill fill = lm::fill_depressions(z, config.boundary);
        const lm::FlowRouting flow = lm::route_flow(z, fill);
        const lm::Drainage drainage =
            lm::accumulate_drainage(flow, fill, world.forcing.rain_m_per_yr);
        water_balanced = water_balances(drainage);
        add_water_fields(snapshot, fill, flow, drainage, true);
    }
    return snapshot;
}

int cmd_run(const fs::path& config_path, const std::optional<fs::path>& from, double years,
            const fs::path& save_path, bool save_routing) {
    const lm::Config config = lm::load_config(config_path);
    // Both checked before any work is done.
    const std::int64_t steps = lm::whole_steps(years, config.time.dt_yr);
    const double dt_s = config.time.dt_yr * lm::seconds_per_year;

    lm::World world;
    bool from_fallback = false;
    if (from) {
        lm::LoadedWorld loaded = load_run_world(*from, config);
        world = std::move(loaded.world);
        from_fallback = loaded.forcing_from_fallback;
    } else {
        world = lm::generate_world(config);
    }
    // The command has no commands to queue, so the forcing stays as it is now.
    const lm::Forcing forcing = world.forcing;
    const double start_s = world.time_s;
    lm::CommandQueue commands;
    const lm::RunResult result = lm::run(world, commands, config.boundary, config.erosion,
                                         config.hillslope, dt_s, steps);

    if (!save_path.parent_path().empty()) {
        fs::create_directories(save_path.parent_path());
    }
    bool water_balanced = true;
    lm::write_snapshot(save_path, run_snapshot(world, config, save_routing, water_balanced));

    const lm::Ledger& rock = result.rock;
    const bool balanced = result.rock_balances();
    const lm::Field2D<double>& z = world.bedrock;
    std::cout << "wrote " << save_path.string() << '\n'
              << "grid " << z.nx() << " x " << z.ny() << ", dx " << z.dx() << " m\n"
              << std::setprecision(15) << result.steps << " steps of "
              << config.time.dt_yr << " yr, from " << start_s / lm::seconds_per_year
              << " yr to " << world.time_s / lm::seconds_per_year << " yr\n"
              << "forcing\n";
    const lm::Forcing configured = lm::forcing_from_config(config);
    print_forcing(lm::uplift_scalar_name, forcing.uplift_m_per_yr, configured.uplift_m_per_yr,
                  from.has_value(), from_fallback);
    print_forcing(lm::rain_scalar_name, forcing.rain_m_per_yr, configured.rain_m_per_yr,
                  from.has_value(), from_fallback);
    std::cout << "erosion: k " << lm::toml_float(config.erosion.k) << ", m "
              << lm::toml_float(config.erosion.m) << ", n " << lm::toml_float(config.erosion.n)
              << "; " << result.eroded_cells << " cell-steps eroded, " << result.clamped_cells
              << " of them clamped\n";
    if (config.erosion.n != 1.0) {
        std::cout << "  slope exponent solver: " << result.iterations << " Newton iterations, "
                  << result.bisected_cells << " cell-steps bisected, "
                  << result.unconverged_cells << " not converged\n";
    }
    std::cout << "hillslope: diffusivity "
              << lm::toml_float(config.hillslope.diffusivity_m2_per_yr) << " m2/yr";
    if (result.steps > 0) {
        std::cout << "; substeps per step: " << result.substeps;
    }
    std::cout << '\n'
              << "rock ledger (m3)\n"
              << "  storage at the start     " << rock.storage_start.value() << '\n'
              << "  in:  uplift              " << result.uplift_m3.value() << '\n'
              << "  in:  diffusion           " << result.diffusion_in_m3.value() << '\n'
              << "  out: erosion             " << result.erosion_m3.value() << '\n'
              << "  out: diffusion           " << result.diffusion_out_m3.value() << '\n'
              << "  storage at the end       " << rock.storage_end.value() << '\n'
              << std::setprecision(3) << "  residual                 " << rock.residual() << '\n'
              << "  rounding limit           " << result.rock_limit_m3 << "  ("
              << (balanced ? "OK" : "FAILED") << ")\n";
    if (result.rock_limit_m3 > 0.0) {
        std::cout << "  |residual| / limit       "
                  << std::abs(rock.residual()) / result.rock_limit_m3 << '\n';
    }
    std::cout << "time per stage (s), all steps\n" << std::fixed << std::setprecision(3);
    for (const lm::Timing& timing : result.timings) {
        std::cout << "  " << std::left << std::setw(10) << timing.name << std::right
                  << timing.seconds << '\n';
    }
    if (!balanced) {
        std::cerr << "lmcli: error: the rock ledger does not balance\n";
        return 1;
    }
    if (!water_balanced) {
        std::cerr << "lmcli: error: the water ledger of the saved ground does not balance\n";
        return 1;
    }
    return 0;
}

// 16 hex digits.
std::string hex64(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

int cmd_info(const fs::path& path) {
    // Reading verifies every checksum; anything wrong throws.
    const lm::Snapshot s = lm::read_snapshot(path);

    std::cout << "format version  " << s.format_version << '\n'
              << "written by      " << s.program_version << '\n'
              << "grid            " << s.nx << " x " << s.ny << ", dx " << s.dx_m << " m, map "
              << s.nx * s.dx_m / 1000.0 << " x " << s.ny * s.dx_m / 1000.0 << " km\n"
              << "origin          (" << s.origin_x_m << ", " << s.origin_y_m << ") m\n"
              << "time            " << s.time_s << " s\n"
              << "rng state      ";
    for (const std::uint64_t word : s.rng_state) {
        std::cout << ' ' << hex64(word);
    }
    std::cout << "\nchecksums       OK (header and " << s.fields.size() << " fields)\n";
    if (!s.scalars.empty()) {
        std::cout << "scalars\n";
        for (const lm::NamedScalar& scalar : s.scalars) {
            std::cout << "  " << scalar.name << "  " << lm::toml_float(scalar.value) << '\n';
        }
    }
    std::cout << "fields\n";
    for (const lm::NamedField& field : s.fields) {
        const auto values = field.data.values();
        const auto [lo, hi] = std::minmax_element(values.begin(), values.end());
        double sum = 0.0;
        for (const double v : values) {
            sum += v;
        }
        std::cout << "  " << field.name << "  f64 " << field.data.nx() << " x " << field.data.ny()
                  << "  min " << *lo << "  max " << *hi << "  mean "
                  << sum / static_cast<double>(values.size()) << "  hash "
                  << hex64(lm::hash_field(field.data)) << '\n';
    }

    std::cout << "config\n";
    std::istringstream config(s.config_text);
    for (std::string line; std::getline(config, line);) {
        std::cout << "  | " << line << '\n';
    }
    return 0;
}

// The whole text must be a number; whole_steps checks which are allowed.
std::optional<double> parse_years(std::string_view text) {
    double value = 0.0;
    const char* const end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return value;
}

// The whole text must be an unsigned decimal integer that fits in 64 bits.
std::optional<std::uint64_t> parse_seed(std::string_view text) {
    std::uint64_t value = 0;
    const char* const end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return value;
}

int run(int argc, char** argv) {
    if (argc < 2) {
        print_usage(std::cerr);
        return 2;
    }

    const std::string_view cmd = argv[1];
    if (cmd == "--version" && argc == 2) {
        std::cout << lm::version_string() << '\n';
        return 0;
    }
    if ((cmd == "--help" || cmd == "-h") && argc == 2) {
        print_usage(std::cout);
        return 0;
    }
    if (cmd == "test-image" && argc == 3) {
        return cmd_test_image(argv[2]);
    }
    if (cmd == "noise-image" && argc == 3) {
        return cmd_noise_image(argv[2], 1);
    }
    if (cmd == "noise-image" && argc == 5 && std::string_view(argv[3]) == "--seed") {
        if (const auto seed = parse_seed(argv[4])) {
            return cmd_noise_image(argv[2], *seed);
        }
    }

    if (cmd == "generate" && (argc == 5 || argc == 6) && std::string_view(argv[3]) == "--out") {
        const bool save = argc == 6 && std::string_view(argv[5]) == "--save";
        if (argc == 5 || save) {
            return cmd_generate(argv[2], argv[4], save);
        }
    }
    if (cmd == "route" && argc == 3) {
        return cmd_route(argv[2], std::nullopt, false);
    }
    if (cmd == "route" && (argc == 5 || argc == 6) && std::string_view(argv[3]) == "--save") {
        const bool routing = argc == 6 && std::string_view(argv[5]) == "--routing";
        if (argc == 5 || routing) {
            return cmd_route(argv[2], fs::path(argv[4]), routing);
        }
    }
    const bool last_is_routing = std::string_view(argv[argc - 1]) == "--routing";
    const int run_args = last_is_routing ? argc - 1 : argc;
    if (cmd == "run" && (run_args == 7 || run_args == 9)) {
        // The options in the order shown by --help.
        std::optional<fs::path> from;
        int next = 3;
        bool ok = true;
        if (run_args == 9) {
            ok = std::string_view(argv[next]) == "--from";
            from = fs::path(argv[next + 1]);
            next += 2;
        }
        if (ok && std::string_view(argv[next]) == "--years" &&
            std::string_view(argv[next + 2]) == "--save") {
            if (const auto years = parse_years(argv[next + 1])) {
                return cmd_run(argv[2], from, *years, argv[next + 3], last_is_routing);
            }
        }
    }
    if (cmd == "info" && argc == 3) {
        return cmd_info(argv[2]);
    }

    std::cerr << "lmcli: unknown command or wrong arguments: '" << cmd << "'\n\n";
    print_usage(std::cerr);
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "lmcli: error: " << e.what() << '\n';
        return 1;
    }
}
