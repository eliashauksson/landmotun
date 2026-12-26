#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "core/field2d.hpp"
#include "core/hash.hpp"
#include "core/number_text.hpp"
#include "core/sea_level.hpp"
#include "core/timer.hpp"
#include "core/units.hpp"
#include "core/version.hpp"
#include "io/config.hpp"
#include "io/heights.hpp"
#include "io/pgm16.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "detail_command.hpp"
#include "report.hpp"
#include "run_command.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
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
           "                    generate terrain and write ground.pgm (+ ground.toml),\n"
           "                    hillshade.png, colour.png and config.toml to <dir>;\n"
           "                    --save adds the snapshot world.lmsnap\n"
           "  route <config> [--heights <file>] [--save <file.lmsnap> [--routing]]\n"
           "                    generate terrain, route its water and print the water ledger\n"
           "                    and the time each stage took; --heights takes the ground from\n"
           "                    a file instead, nx * ny little-endian float64 metres, south\n"
           "                    row first;\n"
           "                    fails if the ledger's relative residual is above 1e-12;\n"
           "                    --save writes a snapshot with drainage area, discharge and\n"
           "                    lake depth; --routing adds the filled surface, routing\n"
           "                    surface and receivers, for tools/python/check_routing.py\n"
           "  run <config> [--from <file.lmsnap>] --years N --save <file.lmsnap>\n"
           "      [--command <time_yr> <name> <value>]... [--routing]\n"
           "                    step a world N years on, in steps of [time] dt_yr (N must\n"
           "                    be a whole number of them), save it and print the rock\n"
           "                    ledger; fails if its residual is above its rounding limit.\n"
           "                    Each step uplifts, lets rivers erode and deposit (stream\n"
           "                    power, [erosion]) and soil creep (diffusion, [hillslope]),\n"
           "                    and slides the slopes over their limit ([landslides]).\n"
           "                    Without --from the world is generated from the config.\n"
           "                    With it, the snapshot's ground, time and forcing are used;\n"
           "                    [map], [boundary], [time], [erosion], [valley_floors],\n"
           "                    [hillslope], [delta] and [landslides] come from the\n"
           "                    config ([map] must match the snapshot's grid).\n"
           "                    The snapshot supplies the values for [terrain], [geology]\n"
           "                    and [sea]. These config sections apply only to new worlds.\n"
           "                    --command changes the forcing during the run: <name>\n"
           "                    is uplift_m_per_yr or rain_m_per_yr, <time_yr> the\n"
           "                    world's time (a snapshot's, not counted from the\n"
           "                    start of this run). It acts from the step boundary\n"
           "                    nearest to that time, or at once if that has passed;\n"
           "                    one that no step of this run reaches is an error and\n"
           "                    nothing is saved. Commands are not saved.\n"
           "                    --routing adds route's fields, drainage and routing, for\n"
           "                    the saved ground and the world's rain\n"
           "  tile <config> [--from <file.lmsnap>] --level L --x X --y Y --out <file>\n"
           "                    write the ground between the cells, made up from them, on\n"
           "                    one tile of 33 x 33 points: level L (-1 to -14) has 2^-L\n"
           "                    points per cell, and tile (0, 0) starts at the south-west\n"
           "                    cell's centre. The file is float64 metres, south row first.\n"
           "                    The world is the config's, or --from's as in run\n"
           "  detail <config> [--from <file.lmsnap>] --level L --cells I0 J0 I1 J1\n"
           "      --out <dir>\n"
           "                    pictures of that ground from the centre of cell (I0, J0)\n"
           "                    to that of (I1, J1), lakes and sea at their level:\n"
           "                    ground.pgm (+ ground.toml), hillshade.png and colour.png,\n"
           "                    at most 4096 points a side; prints how far the ground is\n"
           "                    off the dry cells' heights, as their mean and at their\n"
           "                    centres, how many cells at shores are held to the water and\n"
           "                    how far that moves their mean, how many are drawn as mounds\n"
           "                    above the dry cells around them, how far the beds beside\n"
           "                    land are off their cells, how much of the shores drawn\n"
           "                    between the points runs straight along the cells, and the\n"
           "                    time a tile takes; and of the rivers with a channel how\n"
           "                    often the ground rises downstream on their lines, how\n"
           "                    often the ground beside them lies below their bed and how\n"
           "                    much it changes along them\n"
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
    const lm::Field2D<double>& z = world.bedrock;  // a new world has no sediment
    const lm::Field2D<double> shade = lm::hillshade(z);

    const std::string config_text =
        lm::format_config(config, lm::resolved_config_header());
    std::vector<fs::path> written = lm::write_exports(dir, z, world.sediment, shade, config_text);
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

void print_route_report(const lm::Field2D<double>& z, double rain,
                        const lm::FlowRouting& routing, const lm::Drainage& drainage,
                        const std::vector<lm::Timing>& timings) {
    const auto area = drainage.area_m2.values();
    const auto discharge = drainage.discharge_m3_s.values();
    const double largest_area_m2 = *std::max_element(area.begin(), area.end());
    const double largest_discharge = *std::max_element(discharge.begin(), discharge.end());
    const lm::Ledger& water = drainage.water;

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
              << (lmcli::water_balances(drainage) ? "OK" : "FAILED") << ", limit "
              << lmcli::water_tolerance << ")\n"
              << std::setprecision(6) << "largest drainage area " << largest_area_m2 / 1e6
              << " km2\n"
              << "largest discharge " << largest_discharge << " m3/s\n"
              << "time per stage (s); fill runs beside routing and order\n";
    lmcli::print_timings(timings);
}

// The config's world, or the world of its settings on the heights of a file.
lm::World route_world(const lm::Config& config, const std::optional<fs::path>& heights_path) {
    if (!heights_path) {
        return lm::generate_world(config);
    }
    lm::Field2D<double> ground(config.map.nx, config.map.ny, config.map.dx_m());
    lm::read_heights(*heights_path, ground);
    return lm::world_on_ground(config, std::move(ground));
}

int cmd_route(const fs::path& config_path, const std::optional<fs::path>& heights_path,
              const std::optional<fs::path>& snapshot_path, bool save_routing) {
    const lm::Config config = lm::load_config(config_path);

    std::vector<lm::Timing> timings;
    const auto timed = [&timings](const char* stage, auto work) {
        const lm::ScopedTimer timer(stage, timings);
        return work();
    };
    const lm::World world = timed("terrain", [&] { return route_world(config, heights_path); });
    // A copy of the bedrock, since a new world has no sediment; too short to time apart.
    const lm::Field2D<double> z = world.elevation();
    const double rain = config.climate.rain_m_per_yr;
    const lm::GroundWater water =
        lm::ground_water(z, config.boundary, lm::sea_level_at(world.sea, world.time_s), rain,
                         timings);
    const lm::DepressionFill& fill = water.fill;
    const lm::FlowRouting& routing = water.routing;
    const lm::Drainage& drainage = water.drainage;

    if (snapshot_path) {
        const lm::ScopedTimer timer("save", timings);
        lm::Snapshot snapshot =
            lm::to_snapshot(world, lm::format_config(config, lm::resolved_config_header()));
        lmcli::add_water_fields(snapshot, fill, routing, drainage, save_routing);
        if (!snapshot_path->parent_path().empty()) {
            fs::create_directories(snapshot_path->parent_path());
        }
        lm::write_snapshot(*snapshot_path, snapshot);
        std::cout << "wrote " << snapshot_path->string() << '\n';
    }

    print_route_report(z, rain, routing, drainage, timings);
    if (!lmcli::water_balances(drainage)) {
        std::cerr << "lmcli: error: the water ledger does not balance\n";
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

// "-60 m, falling for 40000 yr more", the level with one decimal at most.
std::string sea_line(const lm::SeaCurve& sea, double time_s) {
    const double level_m = std::round(10.0 * lm::sea_level_at(sea, time_s)) / 10.0;
    const lm::SeaMoment moment = lm::sea_moment_at(sea, time_s);
    return std::format("{} m, {} for {:.0f} yr more", lm::number_text(level_m),
                       lm::sea_part_name(moment.part), std::round(moment.left_yr));
}

int cmd_info(const fs::path& path) {
    // Reading verifies every checksum; anything wrong throws.
    const lm::Snapshot s = lm::read_snapshot(path);
    const lm::SeaCurve sea = lm::sea_of_snapshot(s);

    std::cout << "format version  " << s.format_version << '\n'
              << "written by      " << s.program_version << '\n'
              << "grid            " << s.nx << " x " << s.ny << ", dx " << s.dx_m << " m, map "
              << s.nx * s.dx_m / 1000.0 << " x " << s.ny * s.dx_m / 1000.0 << " km\n"
              << "origin          (" << s.origin_x_m << ", " << s.origin_y_m << ") m\n"
              << "time            " << s.time_s << " s\n";
    if (sea.moves()) {
        std::cout << "sea level       " << sea_line(sea, s.time_s) << '\n';
    }
    std::cout << "rng state      ";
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

// The whole text must be a number that fits in T; for an unsigned T, a decimal
// integer without a sign.
template <typename T>
std::optional<T> parse_number(std::string_view text) {
    T value{};
    const char* const end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return value;
}

// The command of `--command <time_yr> <name> <value>`. Nothing if the time or the
// value is not a number; throws for a name that is not a forcing's.
std::optional<lm::Command> parse_command(std::string_view time, std::string_view name,
                                         std::string_view value) {
    const auto time_yr = parse_number<double>(time);
    const auto rate = parse_number<double>(value);
    if (!time_yr || !rate) {
        return std::nullopt;
    }
    lm::CommandKind kind;
    if (name == lm::uplift_scalar_name) {
        kind = lm::CommandKind::set_uplift_rate;
    } else if (name == lm::rain_scalar_name) {
        kind = lm::CommandKind::set_rain;
    } else {
        throw std::runtime_error("--command: unknown name '" + std::string(name) + "'; use " +
                                 lm::uplift_scalar_name + " or " + lm::rain_scalar_name);
    }
    return lm::Command{*time_yr * lm::seconds_per_year, kind, *rate};
}

// `run <config> [--from F] --years N --save F [--command T NAME V]... [--routing]`,
// the options in the order shown by --help, carried out. Nothing if the arguments
// are not that.
std::optional<int> try_run(int argc, char** argv) {
    const bool routing = std::string_view(argv[argc - 1]) == "--routing";
    const int end = routing ? argc - 1 : argc;
    std::optional<fs::path> from;
    int next = 3;
    if (next + 1 < end && std::string_view(argv[next]) == "--from") {
        from = fs::path(argv[next + 1]);
        next += 2;
    }
    if (next + 3 >= end || std::string_view(argv[next]) != "--years" ||
        std::string_view(argv[next + 2]) != "--save") {
        return std::nullopt;
    }
    // whole_steps checks which numbers of years are allowed.
    const auto years = parse_number<double>(argv[next + 1]);
    if (!years) {
        return std::nullopt;
    }
    const fs::path save = argv[next + 3];
    std::vector<lm::Command> commands;
    for (next += 4; next + 3 < end && std::string_view(argv[next]) == "--command"; next += 4) {
        const auto command = parse_command(argv[next + 1], argv[next + 2], argv[next + 3]);
        if (!command) {
            return std::nullopt;
        }
        commands.push_back(*command);
    }
    if (next != end) {
        return std::nullopt;
    }
    return lmcli::cmd_run(argv[2], from, *years, save, commands, routing);
}

// `route <config> [--heights F] [--save F [--routing]]`, carried out. Nothing if
// the arguments are not that.
std::optional<int> try_route(int argc, char** argv) {
    std::optional<fs::path> heights;
    std::optional<fs::path> save;
    int next = 3;
    if (next + 1 < argc && std::string_view(argv[next]) == "--heights") {
        heights = fs::path(argv[next + 1]);
        next += 2;
    }
    if (next + 1 < argc && std::string_view(argv[next]) == "--save") {
        save = fs::path(argv[next + 1]);
        next += 2;
    }
    const bool routing = save && next < argc && std::string_view(argv[next]) == "--routing";
    if (routing) {
        ++next;
    }
    if (next != argc) {
        return std::nullopt;
    }
    return cmd_route(argv[2], heights, save, routing);
}

// `tile <config> [--from F] --level L --x X --y Y --out F` and `detail <config>
// [--from F] --level L --cells I0 J0 I1 J1 --out D`, carried out. Nothing if the
// arguments are not that.
std::optional<int> try_detail(int argc, char** argv) {
    const std::vector<std::string_view> args(argv + 1, argv + argc);
    std::size_t next = 2;
    std::optional<fs::path> from;
    if (next + 1 < args.size() && args[next] == "--from") {
        from = fs::path(args[next + 1]);
        next += 2;
    }
    // Takes `name` and the whole numbers after it.
    const auto take = [&args, &next](std::string_view name, std::size_t count) {
        std::vector<int> values;
        if (next + count < args.size() && args[next] == name) {
            for (std::size_t k = 1; k <= count; ++k) {
                if (const auto value = parse_number<int>(args[next + k])) {
                    values.push_back(*value);
                }
            }
        }
        next += count + 1;
        return values.size() == count ? std::optional(values) : std::nullopt;
    };
    const auto out = [&args, &next] { return next + 2 == args.size() && args[next] == "--out"; };
    const auto level = take("--level", 1);
    if (args[0] == "tile") {
        const auto x = take("--x", 1);
        const auto y = take("--y", 1);
        if (level && x && y && out()) {
            return lmcli::cmd_tile(args[1], from, {(*level)[0], (*x)[0], (*y)[0]},
                                   args[next + 1]);
        }
    } else {
        const auto cells = take("--cells", 4);
        if (level && cells && out()) {
            return lmcli::cmd_detail(args[1], from, (*level)[0], {(*cells)[0], (*cells)[1]},
                                     {(*cells)[2], (*cells)[3]}, args[next + 1]);
        }
    }
    return std::nullopt;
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
        if (const auto seed = parse_number<std::uint64_t>(argv[4])) {
            return cmd_noise_image(argv[2], *seed);
        }
    }

    if (cmd == "generate" && (argc == 5 || argc == 6) && std::string_view(argv[3]) == "--out") {
        const bool save = argc == 6 && std::string_view(argv[5]) == "--save";
        if (argc == 5 || save) {
            return cmd_generate(argv[2], argv[4], save);
        }
    }
    if (cmd == "route" && argc >= 3) {
        if (const auto code = try_route(argc, argv)) {
            return *code;
        }
    }
    if (cmd == "run") {
        if (const auto code = try_run(argc, argv)) {
            return *code;
        }
    }
    if ((cmd == "tile" || cmd == "detail") && argc >= 3) {
        if (const auto code = try_detail(argc, argv)) {
            return *code;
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
