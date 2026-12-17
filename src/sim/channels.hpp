#pragma once

// Rivers and hillsides on separate cells (AF1): with [erosion] channel_area_m2
// above 0, the river law acts on river cells only, creep and landslides on hillside
// cells only, and what creep and landslides bring to a river cell goes down the
// river within the step. The split is TTLEM's (Campforts et al. 2017, Earth Surface
// Dynamics 5, 47, Eq. 6: rivers "instantaneously excavate all material entering
// rivers from adjacent hillslopes"). Why: docs/studies/accuracy-review.md, Results 4
// and 5. All with the rules of IEEE double arithmetic (no fused multiply-add).
// tools/python/check_step.py is the second version.
//
// RIVER CELLS. In a step where erosion runs and channel_area_m2 > 0, a dry cell
// (neither base level nor a lake cell) is a river cell if
//   area_m2[c] >= channel_area_m2
// with the drainage area of the step's start, and a hillside cell if not. They are
// found once a step. In any other step there are neither: every stage then treats
// all dry cells alike, as it did before AF1.
//   The area grows downstream, so the receiver of a river cell is a river cell, a
// lake cell or base level, never a hillside cell, and all that drains into a
// hillside cell is hillside or lake cells.
//
// WHAT EACH STAGE DOES with them:
//   - Rivers (sim/erosion.hpp, ONE PASS): a hillside cell is treated as a lake cell
//     is. It is at h_up before the first pass and in every pass, and passes on what
//     arrives, which is 0.
//   - Creep (sim/diffusion.hpp): a river cell never changes, and its value in a flux
//     is its ground. With f the flux of a hillside cell from a river neighbour:
//     if f < 0, -f is HANDED OVER to the neighbour; if f > 0 (the river cell is the
//     higher), f = 0.0: no creep leaves a river cell.
//   - Landslides (sim/landslides.hpp): a river cell is fixed. It never fails, its
//     value is its ground, bedrock + sediment as stored, and what reaches it is
//     HANDED OVER.
//
// THE HAND-OVER. handed[c], metres of height over one cell, is 0 in every cell at
// the step's start. Creep adds each -f to it, in the order the contacts are met,
// then landslides add what reaches the cell, in the runout and then in each sweep.
// Each is a plain sum: handed[c] = handed[c] + v.
//
// PASSING DOWN, once, after the landslides and before the lakes fill: FLUX
// (sim/erosion.hpp) once more, with handed[c] in place of h_up[c] - h[c]. Where a
// lake's group g has its exit, it has `river` already (what it took of the rivers'
// flux), so
//   left     = capacity - river
//   taken    = min(max(pending, 0.0), left)
//   river    = min(capacity, river + taken)
// and pending - taken goes on, as in FLUX. What arrives at a root of the stack
// leaves the land: at a mouth cell it is added to the mouth's V (SOURCES,
// sim/deltas.hpp), elsewhere it leaves the map. The sum over the roots is an output
// of the rock ledger (sim/evolution.hpp). The walk runs a piece of the stack at a time
// (sim/flow.hpp), and ROUNDING and what the lakes took are added in the order of one
// walk.
//   So the hand-over is one-way: the river carries all of it, whatever its slope, and
// no land cell takes any. With deposition (g > 0) that is a shortcut: handed rock is
// no part of the flux Q that the passes see, so rivers deposit less than g says, and
// less on finer cells (A DEPARTURE FROM THE PAPER, sim/erosion.hpp).
//
// ROUNDING, for the rock ledger, times dx * dx: half the spacing of doubles at each
// sum into handed[c]; at each sum of the walk, as FLUX counts them; and, at each
// exit, at `left` and at river + taken. The sum into a mouth's V is counted with
// the mouths' other sums.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/field2d.hpp"
#include "core/ledger.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/flux_walk.hpp"
#include "sim/lakes.hpp"

namespace lm {

struct RiverCells {
    std::vector<std::uint8_t> river;  // 1 for a river cell, 0 for any other
    std::size_t rivers = 0;
    std::size_t hillsides = 0;
};

// RIVER CELLS, and how many there are of the two kinds.
// channel_area_m2 must be above 0. Throws std::invalid_argument for fields on
// different grids.
RiverCells find_river_cells(const DepressionFill& fill, const Field2D<double>& area_m2,
                            double channel_area_m2);

// THE HAND-OVER of a step that has river cells. Both spans hold one value per cell.
struct HandOver {
    std::span<const std::uint8_t> river;  // from find_river_cells
    std::span<double> handed;             // m
    double rounding_m = 0.0;              // of the sums into handed

    bool fits(std::size_t cells) const {
        return river.size() == cells && handed.size() == cells;
    }
    bool is_river(std::size_t c) const { return river[c] != 0; }
    void add(std::size_t c, double v) {
        handed[c] += v;
        rounding_m += half_spacing(handed[c]);
    }
};

struct PassedDown {
    double lake_m3 = 0.0;      // what lakes took, m^3
    double out_m3 = 0.0;       // what arrived at base level, the mouths included, m^3
    double rounding_m3 = 0.0;  // ROUNDING, that of hand_over included, m^3
};

// Working space of pass_down for these lakes and this routing, about 8 bytes a cell. A
// step makes it before it changes the world, so that running out of memory cannot stop
// it half done.
struct PassingSpace {
    detail::WalkTerms rounding;
    detail::WalkTerms taken;

    PassingSpace(const FlowRouting& routing, const LakeGroups& lakes)
        // ROUNDING: one term a cell, and three at an exit. What a group took: one.
        : rounding(routing, lakes, 1, 3), taken(routing, lakes, 0, 1) {}
};

// PASSING DOWN. routing is that of the ground at the start of the step. Adds to
// lakes.river and to the V of the mouths. q is working space with one value per
// cell, and space is made for this routing and these lakes.
PassedDown pass_down(const HandOver& hand_over, const FlowRouting& routing, LakeGroups& lakes,
                     RiverMouths& mouths, std::span<double> q, PassingSpace& space,
                     double dx_m);

}  // namespace lm
