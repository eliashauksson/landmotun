#include "io/preview.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <ios>
#include <stdexcept>
#include <string>

#include "io/pgm16.hpp"
#include "io/png.hpp"

namespace lm {

namespace {

struct Range {
    double lo;
    double hi;
};

// Also the check that every value is finite.
Range finite_range(const Field2D<double>& field, const char* what) {
    if (field.empty()) {
        throw std::invalid_argument(std::string(what) + ": field is empty");
    }
    Range range{field(0, 0), field(0, 0)};
    for (const double v : field.values()) {
        if (!std::isfinite(v)) {
            throw std::invalid_argument(std::string(what) + ": value is not finite");
        }
        range.lo = std::min(range.lo, v);
        range.hi = std::max(range.hi, v);
    }
    return range;
}

std::uint8_t to_byte(double unit) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(unit, 0.0, 1.0) * 255.0));
}

using Rgb = std::array<double, 3>;  // each in [0, 1]

// Evenly spaced stops from low to high ground.
// shaders/map.frag has the same stops and the same mapping from height to
// colour. Change both together; `landmotun --check-shading` compares them.
constexpr std::array<Rgb, 6> ramp = {{
    {0.20, 0.38, 0.24},  // dark green
    {0.45, 0.60, 0.31},  // green
    {0.80, 0.76, 0.47},  // sand
    {0.65, 0.49, 0.31},  // brown
    {0.62, 0.59, 0.57},  // grey
    {0.97, 0.97, 0.97},  // near white
}};

void write_text(const std::filesystem::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

}  // namespace

std::array<double, 3> ramp_colour(double t) {
    const double position = std::clamp(t, 0.0, 1.0) * static_cast<double>(ramp.size() - 1);
    const std::size_t below = std::min(static_cast<std::size_t>(position), ramp.size() - 2);
    const double f = position - static_cast<double>(below);
    Rgb colour{};
    for (std::size_t c = 0; c < colour.size(); ++c) {
        colour[c] = ramp[below][c] + f * (ramp[below + 1][c] - ramp[below][c]);
    }
    return colour;
}

Quantised16 quantise16(const Field2D<double>& field) {
    const Range range = finite_range(field, "quantise16");
    constexpr double max_code = 65535.0;

    Quantised16 result;
    result.offset = range.lo;
    result.scale = (range.hi - range.lo) / max_code;
    // write_pgm16 rejects a zero scale. This covers a flat field, and a range
    // so tiny that the division rounds to zero.
    if (result.scale == 0.0) {
        result.scale = 1.0;
    }
    result.codes = Field2D<std::uint16_t>(field.nx(), field.ny(), field.dx(), field.origin_x(),
                                          field.origin_y());
    const auto values = field.values();
    const auto codes = result.codes.values();
    for (std::size_t k = 0; k < values.size(); ++k) {
        const double code = std::round((values[k] - result.offset) / result.scale);
        codes[k] = static_cast<std::uint16_t>(std::clamp(code, 0.0, max_code));
    }
    return result;
}

void write_height_pgm(const std::filesystem::path& pgm_path, const Field2D<double>& z) {
    const Quantised16 q = quantise16(z);
    write_pgm16(pgm_path, q.codes, q.scale, q.offset);
}

std::vector<std::uint8_t> grey_pixels(const Field2D<double>& values) {
    finite_range(values, "grey_pixels");
    std::vector<std::uint8_t> pixels;
    pixels.reserve(values.size());
    for (int j = values.ny() - 1; j >= 0; --j) {  // north-up
        for (int i = 0; i < values.nx(); ++i) {
            pixels.push_back(to_byte(values(i, j)));
        }
    }
    return pixels;
}

std::vector<std::uint8_t> colour_pixels(const Field2D<double>& z, const Field2D<double>& shade) {
    const Range range = finite_range(z, "colour_pixels");
    finite_range(shade, "colour_pixels");
    if (shade.nx() != z.nx() || shade.ny() != z.ny()) {
        throw std::invalid_argument("colour_pixels: shade and z differ in size");
    }
    const double span = range.hi - range.lo;

    std::vector<std::uint8_t> pixels;
    pixels.reserve(3 * z.size());
    for (int j = z.ny() - 1; j >= 0; --j) {  // north-up
        for (int i = 0; i < z.nx(); ++i) {
            const Rgb colour = ramp_colour(span > 0.0 ? (z(i, j) - range.lo) / span : 0.0);
            const double light = std::clamp(shade(i, j), 0.0, 1.0);
            for (const double channel : colour) {
                pixels.push_back(to_byte(channel * light));
            }
        }
    }
    return pixels;
}

void write_grey_png(const std::filesystem::path& path, const Field2D<double>& values) {
    write_png8(path, values.nx(), values.ny(), 1, grey_pixels(values));
}

void write_colour_png(const std::filesystem::path& path, const Field2D<double>& z,
                      const Field2D<double>& shade) {
    write_png8(path, z.nx(), z.ny(), 3, colour_pixels(z, shade));
}

std::vector<std::filesystem::path> write_pictures(const std::filesystem::path& dir,
                                                  const Field2D<double>& ground,
                                                  const Field2D<double>& shade) {
    std::filesystem::create_directories(dir);
    const std::filesystem::path pgm = dir / "ground.pgm";
    const std::filesystem::path hillshade_png = dir / "hillshade.png";
    const std::filesystem::path colour_png = dir / "colour.png";
    write_height_pgm(pgm, ground);
    write_grey_png(hillshade_png, shade);
    write_colour_png(colour_png, ground, shade);
    return {pgm, pgm16_sidecar_path(pgm), hillshade_png, colour_png};
}

std::vector<std::filesystem::path> write_exports(const std::filesystem::path& dir,
                                                 const Field2D<double>& ground,
                                                 const Field2D<double>& sediment,
                                                 const Field2D<double>& shade,
                                                 std::string_view config_text) {
    finite_range(ground, "write_exports");
    finite_range(shade, "write_exports");
    const Range thickness = finite_range(sediment, "write_exports");
    if (!(same_grid(ground, shade) && same_grid(ground, sediment))) {
        throw std::invalid_argument("write_exports: the fields differ in size");
    }

    std::vector<std::filesystem::path> written = write_pictures(dir, ground, shade);
    const std::filesystem::path config = dir / "config.toml";
    write_text(config, config_text);
    written.push_back(config);

    const std::filesystem::path loose = dir / "sediment.pgm";
    if (thickness.lo != 0.0 || thickness.hi != 0.0) {
        write_height_pgm(loose, sediment);
        written.push_back(loose);
        written.push_back(pgm16_sidecar_path(loose));
    } else {
        std::filesystem::remove(loose);
        std::filesystem::remove(pgm16_sidecar_path(loose));
    }
    return written;
}

}  // namespace lm
