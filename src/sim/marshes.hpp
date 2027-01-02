#pragma once

// Marshes (S63a): mud that the sea carries away from the river mouths builds up the low
// ground that sank in the step, as salt marshes do. So a plain that sinks stays above the
// sea where no river passes. Off without sinking ground and without mud: a sinking_share of
// 0 or a kept_share of 1. tools/python/check_step.py is the second version.
//
// MARSHES, after the deltas of a step (step 4c of sim/evolution.hpp), with the rules of
// IEEE double arithmetic (no fused multiply-add). Volumes are metres of height over one
// cell, as in sim/deltas.hpp. fill is the step's, so base_level and the level of the sea
// are those of its step 1; bedrock and sediment are as the deltas left them; RISE is that
// of sim/uplift.hpp, below 0 where the ground sank.
//   mud  = the B of THE SHARE (sim/deltas.hpp) of all the step's sources, added up in
//          their ORDER with a compensated sum
//   top  = fill.sea_level_m + marsh_height_m
//   need = 0   if base_level is not 0, or not (sediment >= marsh_least_sediment_m)
//          std::max(std::min(-RISE, top - (bedrock + sediment)), 0.0)   else
//   N    = the compensated sum of every need above 0, in increasing cell index
//   part = std::min(1.0, mud / N)
//   d    = part * need;  where d > 0:  sediment = sediment + d
// If mud or N is not above 0, nothing happens.
//
// So a marsh only makes up for the sinking: it raises a cell by at most what the cell sank
// in that step, for any step length, and never above the top. Ground that rises or stays
// has no need, and a pond that is deep already stays as deep as it is. The least sediment
// makes it a rule for plains: bare rock at the shore sinks as before. With too little mud
// every cell gets the same part of its need, so no order of the cells matters but for the
// last bits of N. The mud is shared over the whole map: how far a cell is from the sea or
// from a mouth is not asked, and a lake cell can have a need like any other.
//
// What the marshes lay down comes off the ledger's outputs (ROCK LEDGER,
// sim/evolution.hpp), where all that reaches a mouth stands. The rest of the mud leaves the
// map in the same step; nothing is kept for the next.
//
// THE CONSTANTS are both chosen, not measured. Of salt marshes it is known that they keep up
// with a sea that rises by several mm a year if its water carries enough mud (Kirwan et al.
// 2010, known here from its summary only), so within a step they are taken to keep up with
// any sinking. A top of 1 m gives nearly the same coast as 0.5 m, and any least sediment
// from 0 to 10 m nearly the same number of ponds.
//
// ROUNDING, for the rock ledger: half the spacing of doubles at the new sediment of each
// cell raised. The d that is added is also the d that is counted, so rounding part, a need
// or the mud costs nothing.

#include <cstdint>
#include <vector>

#include "core/field2d.hpp"
#include "sim/depressions.hpp"
#include "sim/uplift.hpp"

namespace lm {

inline constexpr double marsh_height_m = 0.5;          // of the top over the sea
inline constexpr double marsh_least_sediment_m = 1.0;  // on a cell that can be a marsh

struct MarshFill {
    double placed_m3 = 0.0;    // what the marshes keep: d added up in blocks, times dx2
    double rounding_m3 = 0.0;  // ROUNDING, m^3
};

// The working space: the cells that need mud, and the need of each, m.
struct LowGround {
    std::vector<std::uint32_t> cells;
    std::vector<double> needs_m;

    void reserve(std::size_t count) {
        cells.reserve(count);
        needs_m.reserve(count);
    }
};

// MARSHES on the ground as the deltas left it. rise and fill are the step's, mud_m is
// DeltaFill::bypass_m. Throws std::invalid_argument, and changes nothing, if fill, bedrock
// and sediment are on different grids, and for a mud_m that is not finite or below 0. A
// CellRise doesn't know its grid, so that rise is on the same one is not checked. With room
// for every cell in low, nothing is allocated.
MarshFill fill_marshes(const CellRise& rise, const DepressionFill& fill, double mud_m,
                       const Field2D<double>& bedrock, Field2D<double>& sediment,
                       LowGround& low);

}  // namespace lm
