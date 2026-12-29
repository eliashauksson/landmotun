#pragma once

// The uplift map (M4, S31; sinking S61, hollows S64a): how much of the forcing's rate each cell
// rises at, or sinks at where it is below 0.
//
// UPLIFT MAP. A field of factors in [-1, 1], made once by world_on_ground from
// the starting ground, then world state (sim/world.hpp). With sinking_share of
// [uplift] above 0 it is THE BROAD PATTERN below with THE HOLLOWS after it, and the
// fades are not looked at.
// With sinking_share 0 it is THE FADE, never below 0, and the pattern's keys are not
// looked at.
//
// THE FADE. Sea is found as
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
// THE BROAD PATTERN (S61). z is the starting ground, m, with the sea at 0 m; the
// other names are keys of [uplift]. With the rules of IEEE double arithmetic (no
// fused multiply-add):
//   used    = min(smoothing_m, double(max(nx, ny)) * dx)
//   m       = THE BLOCK, below: how many cells of a line are smoothed as one
//   wide    = double(m) * dx
//   r       = floor(3.0 * used / wide), and 0 if used is 0
//   w[d]    = exp(-0.5 * (q * q)),  q = double(d) * wide / used,  d = 0..r   (w[0] = 1)
//   total   = w[0] + 2.0 * (w[1] + w[2] + ... + w[r]), added in that order; each
//             w[d] is then divided by it
//   line    = what a line of n cells z[0..n-1] becomes:
//     c[i]  = the mean of block i, the cells i * m to i * m + m - 1; c = z if m = 1. Else
//             the sum, from 0.0, of z[first + k] + z[last - k] for k = 0..floor(m / 2) - 1
//             in this order, then + the middle cell if m is odd, divided by double(m)
//     s[i]  = w[0] * c[i], then for d = 1..r in this order: + w[d] * (c[i - d] + c[i + d])
//     cell  = s if m = 1. Else, for cell o = 0..m - 1 of block i, with t = 2 * o + 1:
//             s[i] if t = m, else near * s[i] + far * s[j], where
//             j = i - 1 if t < m and i + 1 if t > m, far = double(|m - t|) / double(2 * m)
//             and near = 1.0 - far: straight lines between the blocks' centres
//             beyond an edge c and s are mirrored about the edge itself (block -1 is
//             block 0, block n / m is the last one), as often as needed
//   s       = 0.5 * (A + B),  A = the lines along the rows, then the columns of that;
//                             B = the lines along the columns, then the rows of that
//   factor  = min(s / full_rise_height_m, 1.0)                      if s >= 0
//           = sinking_share * max(s / full_sinking_depth_m, -1.0)   if s < 0
// The sum of two mirrored values before anything else is done with them makes a mirrored
// map give the mirrored bits, the mean of the two orders makes a transposed one give the
// transposed bits. The pattern does not ask what is sea; THE HOLLOWS do. `used` bounds
// the time: a smoothing as long as the longer side already leaves less than 1 % of the
// longest wave that a mirrored map holds (exp(-pi^2 / 2)).
// tools/python/check_uplift_map.py is the second version, of THE HOLLOWS too.
//
// THE HOLLOWS (S64a), after THE BROAD PATTERN. A hollow is a cell of the starting ground
// at or below 0 m that is not sea (SEA, sim/depressions.hpp, with the sea at 0 m):
//   factor = max(factor, 0.0)   on a hollow; every other cell keeps its factor
// So a hollow inland does not sink, and rivers fill it for good. One whose surroundings
// are high rises, as THE BROAD PATTERN says. Only the start counts: ground that starts as
// sea goes on sinking where a falling sea cuts it off, and so does inland ground that
// starts above 0 m, also beside a hollow. So the factor can jump at a hollow's shore, by up
// to sinking_share.
//
// THE BLOCK (S64). The largest m that divides both nx and ny and for which
// double(m) * dx * smoothing_blocks <= used; 1 if there is none. The smoothed ground is so
// even over 1/120 of the smoothing length that straight lines between such points are off
// by about 1e-5 of the range of the ground's heights. Ground that jumps from one column to
// the next in step with the blocks is off by more, up to about 1e-3 of the jumps. Without blocks the
// work for each cell grows as the cells shrink: 6 km on 4096 x 4096 cells of 2.4 m took
// a minute. With the default 6 km, m is 1 on cells above 25 m. A
// count of cells with few divisors, such as a prime, can leave m at 1 and be slow.
//
// RISE. What cell k moves up by in a step of rise_m = rate * dt (metres), by
// CellRise below, the one place that says it. Below 0 the cell sinks.
//   base-level cell that is not sea (an outlet cell), with a map:
//                 rise_m * factor[k] if factor[k] is below 0, else 0
//   any other cell with a map:
//                 rise_m * factor[k]   (factor 1 gives rise_m, bit for bit)
//   without one:  rise_m, except 0 on every base-level cell (M3's rule; the
//                 world of a snapshot saved before S31 has no map)
// Every use of the uplift per cell goes through it. Erosion's tolerance
// (PASSES, sim/erosion.hpp) keeps the scalar rise_m, the most any cell moves, up or
// down, since the factor is at most 1 in size.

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

// How many blocks the smoothing length holds at least (THE BLOCK), and how many cells of a
// line make one block. used_m is `used`.
inline constexpr double smoothing_blocks = 120.0;
int smoothing_block(int nx, int ny, double dx, double used_m);

// The s of THE BROAD PATTERN, m: the ground smoothed over smoothing_m, which must be
// finite and >= 0. Uses all threads (core/parallel.hpp).
Field2D<double> smoothed_ground(const Field2D<double>& ground, double smoothing_m);

// The map of the starting ground. Throws std::invalid_argument for a sinking_share
// outside 0 to 1. With a share of 0, also for a fade that is not finite or is
// negative, and as fill_depressions does for the ground and the boundary
// (sim/depressions.hpp), except with every edge closed: then there is no sea and the
// ground is not checked. With a share above 0, also for a smoothing that is negative
// or not finite, a full height or depth that is not finite and above 0, and ground
// that is not finite, and for ground too large to flood (sim/depressions.hpp). With every
// edge closed there is no sea, so all ground at or below 0 m is a hollow.
Field2D<double> make_uplift_factor(const Field2D<double>& ground, const BoundaryConfig& boundary,
                                   const UpliftConfig& uplift);

// The rise of every cell in one step, RISE above. fill is the step's.
class CellRise {
public:
    // factor may be empty (no map), else on the grid of fill.
    CellRise(double rise_m, const Field2D<double>& factor, const DepressionFill& fill);

    double operator()(std::size_t k) const {
        if (factor_.empty()) {
            return base_[k] != 0 ? 0.0 : rise_m_;
        }
        const bool dry_outlet = base_[k] != 0 && sea_[k] == 0;
        return dry_outlet && !(factor_[k] < 0.0) ? 0.0 : rise_m_ * factor_[k];
    }

    // The most any cell moves, up or down: rise_m.
    double largest() const { return rise_m_; }

private:
    double rise_m_;
    std::span<const double> factor_;
    std::span<const std::uint8_t> base_;
    std::span<const std::uint8_t> sea_;
};

}  // namespace lm
