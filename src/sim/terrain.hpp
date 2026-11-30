#pragma once

// Initial terrain: fractal Brownian motion (fBm), a sum of octaves of the
// gradient noise in sim/noise.hpp. See docs/models/terrain-noise.md.
//
// FROZEN DEFINITION. Terrain golden hashes depend on every detail below.
// Changing any of it changes all generated terrain.
//
//   Inputs         TerrainConfig: seed, base_wavelength_m, relief_m, octaves,
//                  lacunarity, gain. Cell size dx and position (x, y), metres.
//
//   Octave draws   sm = SplitMix64(seed). For k = 0 .. octaves-1, in this
//                  order, three calls to sm.next() each:
//                    seed_k = sm.next()
//                    ox_k   = u64_to_unit_double(sm.next())   in [0, 1)
//                    oy_k   = u64_to_unit_double(sm.next())   in [0, 1)
//
//   Wavelength     l_0 = base_wavelength_m,  l_{k+1} = l_k / lacunarity
//   Amplitude      a_0 = 1,                  a_{k+1} = a_k * gain
//                  (repeated division and multiplication, not pow)
//
//   Octave value   n_k = gradient_noise2(x / l_k + ox_k, y / l_k + oy_k,
//                                        seed_k)
//
//   Nyquist rule   octave k is left out when l_k < 2 * dx. An octave with
//                  l_k == 2 * dx is kept.
//
//   Sum            F = 0.0
//                  for each kept k, in increasing order:  F += a_k * n_k
//
//   Normaliser     S = 0.0
//                  for ALL configured k, in increasing order:  S += a_k
//                  A = M * S,  M = sqrt(2)/2 as a double
//                  (std::numbers::sqrt2 / 2), the largest |n| of one octave
//
//   Height         z = relief_m * (F / A), metres
//
// Why the offsets: gradient noise is zero at its lattice points. With
// lacunarity 2 and no offsets, every octave's lattice would contain octave
// 0's lattice, so z would be exactly 0 on a base_wavelength_m grid whatever
// the seed.
//
// Why A uses all octaves: so that a kept octave has the same amplitude in
// metres at every cell size. A coarser grid only loses the finest octaves.
//
// Properties:
//   - |z| <= relief_m, because |F| <= A. The bound needs every octave to be at
//     its extreme at once, so real terrain stays well inside it: with the
//     default settings the largest |z| on a map is typically 0.5 * relief_m
//     and the standard deviation 0.17 * relief_m (see the model card).
//   - Heights are spread around 0 m. One map's mean and share below 0 m can be
//     well off centre when it holds only a few base wavelengths.
//   - z at a point does not depend on nx, and depends on dx only through which
//     octaves are kept.
//   - If l_0 < 2 * dx no octave is kept and z is 0 everywhere.
//
// Reproducibility: apart from the noise, only +, -, * and / are used. Builds
// use -ffp-contract=off.

#include <cstdint>
#include <span>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"

namespace lm {

struct FbmOctave {
    std::uint64_t seed = 0;
    double offset_x = 0.0;      // lattice units, [0, 1)
    double offset_y = 0.0;      // lattice units, [0, 1)
    double wavelength_m = 0.0;  // l_k
    double amplitude = 0.0;     // a_k, relative to the first octave
};

// All configured octaves, in order, including those a coarse grid leaves out.
// Throws std::invalid_argument unless octaves >= 1, base_wavelength_m > 0,
// lacunarity > 1 and 0 < gain <= 1, all finite.
std::vector<FbmOctave> fbm_octaves(const TerrainConfig& terrain);

// How many leading octaves pass the Nyquist rule at cell size dx_m.
// Wavelengths never increase with k, so the kept octaves are always the first.
int fbm_kept_octaves(std::span<const FbmOctave> octaves, double dx_m);

// Height in metres at world position (x_m, y_m) on a grid of cell size dx_m.
// `octaves` must be the full list from fbm_octaves. Throws
// std::invalid_argument if it is empty, if relief_m is negative or not finite,
// if dx_m is not finite and positive, or if a position is outside the range
// that gradient_noise2 accepts.
double fbm_height_m(double x_m, double y_m, std::span<const FbmOctave> octaves,
                    double relief_m, double dx_m);

// fbm_height_m at every cell centre of the map described by config. The origin
// is (0, 0).
Field2D<double> generate_bedrock(const Config& config);

}  // namespace lm
