#pragma once

// Self-written 2D gradient noise (D13) in the style of Ken Perlin, "Improving
// Noise", SIGGRAPH 2002: a quintic fade over gradients on an integer lattice.
// Unlike Perlin's code there is no permutation table: a stateless hash of
// (ix, iy, seed) picks each lattice point's gradient, so the noise does not
// repeat every 256 cells.
//
// FROZEN DEFINITION. Terrain golden hashes depend on every detail below.
// Changing any of it changes all generated terrain.
//
//   Lattice cell   ix = floor(x), fx = x - floor(x); the same for y.
//
//   Hash           mix = splitmix64_mix, INC = SplitMix64::increment,
//   (all uint64)   h = mix(seed + INC)
//                  h = mix((h ^ ix) + INC)
//                  h = mix((h ^ iy) + INC)
//                  (ix, iy converted to uint64 as two's complement)
//
//   Gradient       noise_gradients[h >> 60]: 16 unit vectors, entry k at
//                  angle k * 22.5 degrees from +x towards +y.
//
//   Corner value   n_ab = g(ix+a, iy+b) . (fx - a, fy - b),  a, b in {0, 1}
//
//   Fade           s(t) = t*t*t*(t*(t*6 - 15) + 10)
//
//   Blend          mix1(a, b, t) = a + t*(b - a)
//                  n = mix1(mix1(n00, n10, s(fx)),
//                           mix1(n01, n11, s(fx)), s(fy))
//
// Properties:
//   - Zero at every lattice point.
//   - Continuous, with continuous first and second derivatives.
//   - Range: |n| <= sqrt(2) follows at once (a weighted average of corner
//     values, each |g . d| <= |d| <= sqrt(2)). The tight bound for unit
//     gradients is sqrt(2)/2, reached at a cell centre when all four
//     gradients point at it.
//
// Reproducibility: only +, -, * and std::floor (exact) are used on the value
// path. No cos/sin/pow (libm may differ between builds) and no std::lerp (its
// exact arithmetic is not specified). Builds use -ffp-contract=off.

#include <array>
#include <cstdint>

namespace lm {

// cos and sin of k * 22.5 degrees, as literals. Checked in tests/test_noise.cpp.
inline constexpr std::array<std::array<double, 2>, 16> noise_gradients = {{
    {1.0, 0.0},
    {0.92387953251128676, 0.38268343236508977},
    {0.70710678118654752, 0.70710678118654752},
    {0.38268343236508977, 0.92387953251128676},
    {0.0, 1.0},
    {-0.38268343236508977, 0.92387953251128676},
    {-0.70710678118654752, 0.70710678118654752},
    {-0.92387953251128676, 0.38268343236508977},
    {-1.0, 0.0},
    {-0.92387953251128676, -0.38268343236508977},
    {-0.70710678118654752, -0.70710678118654752},
    {-0.38268343236508977, -0.92387953251128676},
    {0.0, -1.0},
    {0.38268343236508977, -0.92387953251128676},
    {0.70710678118654752, -0.70710678118654752},
    {0.92387953251128676, -0.38268343236508977},
}};

// Hash of a lattice point (see above). Its top 4 bits select the gradient.
std::uint64_t noise_lattice_hash(std::int64_t ix, std::int64_t iy, std::uint64_t seed);

// The noise between four lattice points, from what their gradients give at the sample
// (n10 is the point to the east, n01 to the north) and where it is between them, 0 to 1
// along each axis: the fade and the blend of the definition above. Also the detail's
// noise (detail/ground.hpp), which has gradients of its own.
inline double noise_blend(double n00, double n10, double n01, double n11, double fx, double fy) {
    const auto fade = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
    const auto blend = [](double a, double b, double t) { return a + t * (b - a); };
    const double u = fade(fx);
    return blend(blend(n00, n10, u), blend(n01, n11, u), fade(fy));
}

// Noise in lattice units: integer (x, y) are the lattice points.
// x and y must be finite with magnitude below 2^52, otherwise throws
// std::invalid_argument.
double gradient_noise2(double x, double y, std::uint64_t seed);

// Noise at a world position in metres, with lattice spacing wavelength_m:
// gradient_noise2(x_m / wavelength_m, y_m / wavelength_m, seed). It knows
// nothing about nx or dx, so a different cell count resamples the same noise.
// wavelength_m must be finite and positive; the quotients must satisfy the
// limit above. Throws std::invalid_argument otherwise.
double gradient_noise2_m(double x_m, double y_m, double wavelength_m, std::uint64_t seed);

}  // namespace lm
