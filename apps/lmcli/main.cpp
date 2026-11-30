#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include "core/field2d.hpp"
#include "core/version.hpp"
#include "io/pgm16.hpp"
#include "io/png.hpp"
#include "sim/noise.hpp"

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
           "                    write noise.png, one octave of gradient noise (seed 1)\n";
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
