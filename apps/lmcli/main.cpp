#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <vector>

#include "core/field2d.hpp"
#include "core/version.hpp"
#include "io/pgm16.hpp"
#include "io/png.hpp"

namespace {

namespace fs = std::filesystem;

void print_usage(std::ostream& out) {
    out << "usage: lmcli <command> [args]\n"
           "\n"
           "commands:\n"
           "  --version         print version and git hash\n"
           "  --help            show this help\n"
           "  test-image <dir>  write gradient.png and pattern.pgm (+ pattern.toml) to <dir>\n";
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
