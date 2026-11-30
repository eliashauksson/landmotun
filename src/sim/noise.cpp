#include "sim/noise.hpp"

#include <cmath>
#include <stdexcept>

#include "core/rng.hpp"

namespace lm {
namespace {

// Below 2^52 doubles still have a fractional part to sample, and the
// conversion to int64 (including ix + 1) is safe.
constexpr double coordinate_limit = 0x1.0p52;

constexpr double fade(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }

constexpr double blend(double a, double b, double t) { return a + t * (b - a); }

// Dot product of the gradient at lattice point (ix, iy) with the offset
// (dx, dy) from that point to the sample.
double corner(std::int64_t ix, std::int64_t iy, std::uint64_t seed, double dx, double dy) {
    const auto& g = noise_gradients[noise_lattice_hash(ix, iy, seed) >> 60];
    return g[0] * dx + g[1] * dy;
}

}  // namespace

std::uint64_t noise_lattice_hash(std::int64_t ix, std::int64_t iy, std::uint64_t seed) {
    constexpr std::uint64_t inc = SplitMix64::increment;
    std::uint64_t h = splitmix64_mix(seed + inc);
    h = splitmix64_mix((h ^ static_cast<std::uint64_t>(ix)) + inc);
    h = splitmix64_mix((h ^ static_cast<std::uint64_t>(iy)) + inc);
    return h;
}

double gradient_noise2(double x, double y, std::uint64_t seed) {
    // Written so that NaN also fails.
    if (!(std::fabs(x) < coordinate_limit && std::fabs(y) < coordinate_limit)) {
        throw std::invalid_argument(
            "gradient_noise2: coordinates must be finite with magnitude below 2^52");
    }

    // floor, not a truncating cast: truncation is wrong for negative values.
    const double x0 = std::floor(x);
    const double y0 = std::floor(y);
    const auto ix = static_cast<std::int64_t>(x0);
    const auto iy = static_cast<std::int64_t>(y0);
    // In [0, 1]. It can round up to exactly 1 for tiny negative x; the result
    // is then the next lattice point's value, which is still continuous.
    const double fx = x - x0;
    const double fy = y - y0;

    const double n00 = corner(ix, iy, seed, fx, fy);
    const double n10 = corner(ix + 1, iy, seed, fx - 1.0, fy);
    const double n01 = corner(ix, iy + 1, seed, fx, fy - 1.0);
    const double n11 = corner(ix + 1, iy + 1, seed, fx - 1.0, fy - 1.0);

    const double u = fade(fx);
    return blend(blend(n00, n10, u), blend(n01, n11, u), fade(fy));
}

double gradient_noise2_m(double x_m, double y_m, double wavelength_m, std::uint64_t seed) {
    if (!(std::isfinite(wavelength_m) && wavelength_m > 0.0)) {
        throw std::invalid_argument("gradient_noise2_m: wavelength must be finite and positive");
    }
    return gradient_noise2(x_m / wavelength_m, y_m / wavelength_m, seed);
}

}  // namespace lm
