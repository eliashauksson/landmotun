#pragma once

// Rock hardness (M4, S34): layers of hard and soft bedrock, tilted and folded.
// Hardness is a factor on bedrock's k (sim/erosion.hpp, THE COLUMN), so
// it changes from cell to cell and, as erosion cuts down, with depth.
//
// FROZEN DEFINITION, since saved worlds and replayed runs depend on it.
// mix = splitmix64_mix (core/rng.hpp), unit = u64_to_unit_double.
//
// GEOLOGY is world state (Geology below, in World). It is made once by
// world_on_ground from [geology] and the terrain seed and saved in the snapshot.
// A run changes only the offsets, with uplift (UPLIFT below). A world with no
// offset field is of uniform rock: every factor is 1. world_on_ground gives that
// when hard_fraction is 0 or hard_k_factor is 1, as no cell could then differ.
//
// MAKING IT, with x, y the cell centre in metres (Field2D::cell_x, cell_y):
//   a      = dip_direction_deg * (pi / 180), the compass bearing the layers dip
//            towards, clockwise from north
//   along  = x * std::sin(a) + y * std::cos(a)
//   seed_f = mix(seed ^ 0x67656f5f666f6c64)            ("geo_fold")
//   offset_m = std::tan(dip_deg * (pi / 180)) * along
//              + fold_amplitude_m * gradient_noise2_m(x, y, fold_wavelength_m, seed_f)
//   salt   = mix(seed ^ 0x67656f5f73616c74) >> 32      ("geo_salt")
// The noise is within +/- sqrt(2)/2, so a fold is at most 0.71 of the amplitude.
// With an amplitude of 0 there is no fold term, and the wavelength is not used.
// All trigonometry and noise happen here, once.
//
// THE ROCK AT THE SURFACE of cell k:
//   zr    = bedrock[k] + offset_m[k]
//   layer = std::floor(zr / layer_thickness_m), held within +/- 9e18
// and the factor of a layer is
//   h     = mix(std::uint64_t(std::int64_t(layer)) ^ salt)
//   hard  = unit(h) < hard_fraction
//   factor = hard_k_factor if hard, else exactly 1.0
// zr is the height of the surface in the rock's own frame. Layers are bins of
// one thickness, each hard or soft on its own, so runs of like bins give layers
// of different thickness, and they never run out. Below the surface of a cell lie
// the layers layer - 1, layer - 2, and so on, which erosion reaches within a step
// (THE COLUMN, sim/erosion.hpp).
//
// UPLIFT. Where a step raises a cell's bedrock by its rise (CellRise,
// sim/uplift.hpp), it lowers the cell's offset by the same (a rise below 0 lowers the
// bedrock and raises the offset), after the factors
// of the step were found and after its erosion was solved. So uplift moves a cell's rock and its layers
// together (zr stays, to rounding), whatever raised or did not raise it in
// earlier steps, and only erosion brings other layers to the top.

#include <cstddef>
#include <cstdint>

#include "core/config.hpp"
#include "core/field2d.hpp"

namespace lm {

struct Geology {
    Field2D<double> offset_m;  // empty: uniform rock, and the rest is unused
    std::uint32_t salt = 0;
    double layer_thickness_m = 0.0;  // > 0
    double hard_fraction = 0.0;      // 0..1
    double hard_k_factor = 1.0;      // above 0, at most 1

    bool uniform() const { return offset_m.empty(); }
};

// MAKING IT for the grid of `grid`. Uniform when the config says so (see above;
// the other keys are then not looked at). Throws std::invalid_argument for
// values outside the ranges of GeologyConfig, or an offset that is not finite.
Geology make_geology(const Field2D<double>& grid, std::uint64_t seed, const GeologyConfig& config);

// Throws std::invalid_argument unless geology is uniform, or its numbers are in
// their ranges and its offsets finite and on the grid of `grid`.
void check_geology(const Geology& geology, const Field2D<double>& grid);

// The layer that height zr of the rock's own frame is in, and a layer's factor,
// by THE ROCK AT THE SURFACE. geology must not be uniform.
std::int64_t rock_layer(const Geology& geology, double zr);
double layer_k_factor(const Geology& geology, std::int64_t layer);

// The factor of cell k, by THE ROCK AT THE SURFACE. geology must not be uniform
// and must pass check_geology for this bedrock.
double rock_k_factor_at(const Field2D<double>& bedrock, const Geology& geology, std::size_t k);

// Whether a factor is hard rock's: soft rock's is exactly 1.
inline bool is_hard_rock(double factor) {
    return factor < 1.0;
}

// The factor of every cell, or an empty field for uniform rock. Checks geology
// as check_geology does.
Field2D<double> rock_k_factor(const Field2D<double>& bedrock, const Geology& geology);

}  // namespace lm
