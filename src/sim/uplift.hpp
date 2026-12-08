#pragma once

// The uplift map (M4, S31): how much of the forcing's rate each cell rises at.
//
// UPLIFT MAP. A field of factors in [0, 1], made once by world_on_ground from
// the starting ground, then world state (sim/world.hpp). Sea is found as
// mark_base_level finds it (sim/depressions.hpp) on that ground. For a cell,
//   n   = the number of cells (whole cells, Euclidean) from this cell's centre
//         to the nearest centre of a cell of the other kind: land for a sea
//         cell, sea for a land cell. Land is every cell that is not sea. It is
//         computed as the square root of the exact integer d2 = di^2 + dj^2
//         (Felzenszwalb & Huttenlocher's transform), so it does not depend on
//         the order of the cells and a mirrored or transposed map gives the
//         mirrored or transposed factors bit for bit.
//   D   = n * dx, metres
//   s   = D - dx / 2 on land, -(D - dx / 2) on sea   (the coast is half way
//         between a land and a sea cell; s is the signed distance inland)
//   factor = clamp((s + offshore) / (inland + offshore), 0, 1)
// with inland = fade_inland_m and offshore = fade_offshore_m of [uplift]. With
// both 0 there is no fade: 1 on land, 0 on sea. A map with no sea has factor
// 1 everywhere, one with no land 0 everywhere. A boundary with every edge
// closed has no sea.
//
// RISE. The uplift of cell k in a step of rise_m = rate * dt (metres), by
// CellRise below, the one place that says it:
//   base-level cell that is not sea (an outlet cell): 0
//   with a map:   rise_m * factor[k]   (factor 1 gives rise_m, bit for bit)
//   without one:  rise_m, except 0 on every base-level cell (M3's rule; the
//                 world of a snapshot saved before S31 has no map)
// Every use of the uplift per cell goes through it. Erosion's tolerance
// (PASSES, sim/erosion.hpp) keeps the scalar rise_m, the largest rise of any
// cell, since the factor is at most 1.

#include <cstddef>
#include <cstdint>
#include <span>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/depressions.hpp"

namespace lm {

// For each cell, the squared distance in cells to the nearest cell where
// source is not 0, exact; -1 where there is none. source is on the grid of the
// result.
Field2D<std::int64_t> squared_distance_to(const Field2D<std::uint8_t>& source);

// The map of the starting ground. Throws std::invalid_argument for a fade that
// is not finite or is negative, and as fill_depressions does for the ground and
// the boundary (sim/depressions.hpp), except with every edge closed: then there
// is no sea and the ground is not checked.
Field2D<double> make_uplift_factor(const Field2D<double>& ground, const BoundaryConfig& boundary,
                                   const UpliftConfig& uplift);

// The rise of every cell in one step, RISE above. fill is the step's.
class CellRise {
public:
    // factor may be empty (no map), else on the grid of fill.
    CellRise(double rise_m, const Field2D<double>& factor, const DepressionFill& fill);

    double operator()(std::size_t k) const {
        if (base_[k] != 0 && (sea_[k] == 0 || factor_.empty())) {
            return 0.0;
        }
        return factor_.empty() ? rise_m_ : rise_m_ * factor_[k];
    }

    // The most any cell rises: rise_m.
    double largest() const { return rise_m_; }

private:
    double rise_m_;
    std::span<const double> factor_;
    std::span<const std::uint8_t> base_;
    std::span<const std::uint8_t> sea_;
};

}  // namespace lm
