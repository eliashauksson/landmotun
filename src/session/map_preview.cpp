#include "session/map_preview.hpp"

#include <algorithm>
#include <cmath>

#include "core/colour_scales.hpp"
#include "core/field2d.hpp"
#include "io/preview.hpp"
#include "sim/hillshade.hpp"
#include "sim/terrain.hpp"

namespace lm {

namespace {

constexpr double steeper = 4.0;
constexpr double least_light = 0.42;
constexpr double sun_light = 0.82;
constexpr double darkest_depth_m = 500.0;
constexpr Rgb shallow_sea = {58.0 / 255.0, 104.0 / 255.0, 160.0 / 255.0};
constexpr Rgb deep_sea = {30.0 / 255.0, 64.0 / 255.0, 114.0 / 255.0};

int cell_of(int point, int points, int cells) {
    return static_cast<int>(std::floor((point + 0.5) * cells / points));
}

Rgb sea_colour(double depth_m) {
    const double part = std::min(depth_m / darkest_depth_m, 1.0);
    Rgb colour{};
    for (std::size_t c = 0; c < colour.size(); ++c) {
        colour[c] = shallow_sea[c] + part * (deep_sea[c] - shallow_sea[c]);
    }
    return colour;
}

// The slopes of heights near the largest double have no value; such land is drawn dark.
double light_at(double shade) {
    return std::isfinite(shade) ? std::min(least_light + sun_light * shade, 1.0) : least_light;
}

}  // namespace

std::array<int, 2> preview_size(const MapConfig& map) {
    const double coarser =
        std::max(1.0, static_cast<double>(std::max(map.nx, map.ny)) / most_preview_cells);
    const auto points = [coarser](int cells) {
        return std::min(std::max(static_cast<int>(std::lround(cells / coarser)), 2), cells);
    };
    return {points(map.nx), points(map.ny)};
}

MapPreview map_preview(const Config& config) {
    const auto [nx, ny] = preview_size(config.map);
    const double dx = config.map.dx_m();
    const std::vector<FbmOctave> octaves = fbm_octaves(config.terrain);
    // Its cell size is the distance between two points over steeper, which makes the slopes so
    // much steeper for the light.
    Field2D<double> z(nx, ny, config.map.width_m / nx / steeper);
    for (int j = 0; j < ny; ++j) {
        const double y = (static_cast<double>(cell_of(j, ny, config.map.ny)) + 0.5) * dx;
        for (int i = 0; i < nx; ++i) {
            const double x = (static_cast<double>(cell_of(i, nx, config.map.nx)) + 0.5) * dx;
            z(i, j) = fbm_height_m(x, y, octaves, config.terrain.relief_m, dx);
        }
    }

    MapPreview preview{.nx = nx, .ny = ny, .rgb = {}};
    const auto heights = z.values();
    preview.highest_m = *std::ranges::max_element(heights);
    preview.sea_share =
        static_cast<double>(std::ranges::count_if(heights, [](double h) { return h < 0.0; })) /
        static_cast<double>(heights.size());

    const Field2D<double> shade = hillshade(z);
    preview.rgb.reserve(3 * z.size());
    for (int j = ny - 1; j >= 0; --j) {
        for (int i = 0; i < nx; ++i) {
            const double h = z(i, j);
            const Rgb colour =
                h < 0.0 ? sea_colour(-h)
                        : ramp_colour(preview.highest_m > 0.0 ? h / preview.highest_m : 0.0);
            const double light = h < 0.0 ? 1.0 : light_at(shade(i, j));
            for (const double channel : colour) {
                preview.rgb.push_back(
                    static_cast<std::uint8_t>(std::lround(255.0 * channel * light)));
            }
        }
    }
    return preview;
}

}  // namespace lm
