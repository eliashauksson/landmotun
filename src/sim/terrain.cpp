#include "sim/terrain.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>

#include "core/rng.hpp"
#include "sim/noise.hpp"

namespace lm {

namespace {

bool finite_positive(double v) { return std::isfinite(v) && v > 0.0; }

}  // namespace

std::vector<FbmOctave> fbm_octaves(const TerrainConfig& terrain) {
    if (terrain.octaves < 1) {
        throw std::invalid_argument("fbm: octaves must be at least 1");
    }
    if (!finite_positive(terrain.base_wavelength_m)) {
        throw std::invalid_argument("fbm: base_wavelength_m must be finite and positive");
    }
    if (!(std::isfinite(terrain.lacunarity) && terrain.lacunarity > 1.0)) {
        throw std::invalid_argument("fbm: lacunarity must be finite and greater than 1");
    }
    if (!(terrain.gain > 0.0 && terrain.gain <= 1.0)) {
        throw std::invalid_argument("fbm: gain must be greater than 0 and at most 1");
    }

    SplitMix64 sm(terrain.seed);
    std::vector<FbmOctave> octaves(static_cast<std::size_t>(terrain.octaves));
    double wavelength_m = terrain.base_wavelength_m;
    double amplitude = 1.0;
    for (FbmOctave& octave : octaves) {
        // Separate statements: the order of the three draws is part of the
        // frozen definition.
        octave.seed = sm.next();
        octave.offset_x = u64_to_unit_double(sm.next());
        octave.offset_y = u64_to_unit_double(sm.next());
        octave.wavelength_m = wavelength_m;
        octave.amplitude = amplitude;
        wavelength_m /= terrain.lacunarity;
        amplitude *= terrain.gain;
    }
    return octaves;
}

int fbm_kept_octaves(std::span<const FbmOctave> octaves, double dx_m) {
    int kept = 0;
    for (const FbmOctave& octave : octaves) {
        if (octave.wavelength_m < 2.0 * dx_m) {
            break;
        }
        ++kept;
    }
    return kept;
}

double fbm_height_m(double x_m, double y_m, std::span<const FbmOctave> octaves,
                    double relief_m, double dx_m) {
    if (octaves.empty()) {
        throw std::invalid_argument("fbm: no octaves");
    }
    if (!(std::isfinite(relief_m) && relief_m >= 0.0)) {
        throw std::invalid_argument("fbm: relief_m must be finite and not negative");
    }
    if (!finite_positive(dx_m)) {
        throw std::invalid_argument("fbm: dx must be finite and positive");
    }

    const auto kept = static_cast<std::size_t>(fbm_kept_octaves(octaves, dx_m));
    double sum = 0.0;
    for (const FbmOctave& octave : octaves.first(kept)) {
        sum += octave.amplitude * gradient_noise2(x_m / octave.wavelength_m + octave.offset_x,
                                                  y_m / octave.wavelength_m + octave.offset_y,
                                                  octave.seed);
    }

    double amplitude_sum = 0.0;
    for (const FbmOctave& octave : octaves) {
        amplitude_sum += octave.amplitude;
    }
    const double normaliser = (std::numbers::sqrt2 / 2.0) * amplitude_sum;

    return relief_m * (sum / normaliser);
}

Field2D<double> generate_bedrock(const Config& config) {
    const std::vector<FbmOctave> octaves = fbm_octaves(config.terrain);
    Field2D<double> bedrock(config.map.nx, config.map.ny, config.map.dx_m());
    for (int j = 0; j < bedrock.ny(); ++j) {
        for (int i = 0; i < bedrock.nx(); ++i) {
            bedrock(i, j) = fbm_height_m(bedrock.cell_x(i), bedrock.cell_y(j), octaves,
                                         config.terrain.relief_m, bedrock.dx());
        }
    }
    return bedrock;
}

}  // namespace lm
