#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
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
#include "core/version.hpp"
#include "io/config.hpp"
#include "io/pgm16.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/snapshot.hpp"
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

void write_text(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

int cmd_generate(const fs::path& config_path, const fs::path& dir, bool save) {
    // Load first, so a bad config creates nothing.
    const lm::Config config = lm::load_config(config_path);
    const lm::World world = lm::generate_world(config);
    const lm::Field2D<double>& z = world.bedrock;  // there is no sediment yet
    const lm::Field2D<double> shade = lm::hillshade(z);

    fs::create_directories(dir);
    const fs::path pgm = dir / "bedrock.pgm";
    const fs::path hillshade_png = dir / "hillshade.png";
    const fs::path colour_png = dir / "colour.png";
    const fs::path resolved = dir / "config.toml";
    lm::write_height_pgm(pgm, z);
    lm::write_grey_png(hillshade_png, shade);
    lm::write_colour_png(colour_png, z, shade);
    const std::string config_text =
        lm::format_config(config, "Resolved config, written by " + lm::version_string());
    write_text(resolved, config_text);
    std::vector<fs::path> written = {pgm, lm::pgm16_sidecar_path(pgm), hillshade_png, colour_png,
                                     resolved};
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

// 16 hex digits.
std::string hex64(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

int cmd_info(const fs::path& path) {
    // Reading verifies every checksum; anything wrong throws.
    const lm::Snapshot s = lm::read_snapshot(path);

    std::cout << "format version  " << lm::snapshot_format_version << '\n'
              << "written by      " << s.program_version << '\n'
              << "grid            " << s.nx << " x " << s.ny << ", dx " << s.dx_m << " m, map "
              << s.nx * s.dx_m / 1000.0 << " x " << s.ny * s.dx_m / 1000.0 << " km\n"
              << "origin          (" << s.origin_x_m << ", " << s.origin_y_m << ") m\n"
              << "time            " << s.time_s << " s\n"
              << "rng state      ";
    for (const std::uint64_t word : s.rng_state) {
        std::cout << ' ' << hex64(word);
    }
    std::cout << "\nchecksums       OK (header and " << s.fields.size() << " fields)\n"
              << "fields\n";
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
