#pragma once

// The floors of valleys (S56): how wide the floor of a river's valley is, and how the ground
// beside the river comes down to it. A river swings from side to side, wears its valley walls
// back and leaves a flat floor, faster in soft rock than in hard, and has a narrow one while
// it cuts down fast. The width is a number of its own for every river cell that drains
// floor_least_area_m2 or more (World::floor_width_m), and only where it is more than a cell
// does the ground show it. The laws are those of Turowski, Bufe & Tofelde 2024 (Earth
// Surface Dynamics 12, 493), their Eq. 15 with nothing coming off the walls, and, for how a
// floor grows, Turowski et al. 2025 (Eqs. 11 to 13). docs/models/valley-floors.md has the
// sources, the values and what is our own. All with the rules of IEEE double arithmetic (no
// fused multiply-add), sqrt(x*x + y*y) and never hypot, whose last bit differs in Python.
// tools/python/step_floors.py is the second version.
//
// WHERE IT ACTS: in a step that carries THE LOAD (sim/channels.hpp), with [valley_floors]
// soft_rate_per_yr above 0. Any other step leaves the widths as they are.
//
// VALLEY FLOORS, the rule. A, N, Q and r are the drainage area, cell count, discharge
// (sim/drainage.hpp) and receiver of the step's start, dt the step in years and dx the
// cell's width.
//
// FLOOR CELLS, right after RIVER CELLS (sim/channels.hpp), from the widths W stored at the
// step's start. A world without widths has none.
//   1. For every river cell c with A[c] >= floor_least_area_m2 and W[c] > dx, in increasing
//      order: each cell f that is neither base level nor under a lake, with
//      A[f] < floor_least_area_m2, whose centre is no further than W[c] / 2 from the line
//      between the centres of c and r[c] is UNDER c's floor. In cells, with u the way from c
//      to r[c] and p that from c to f:
//        t = clamp((p.x * u.x + p.y * u.y) / (u.x * u.x + u.y * u.y), 0, 1)
//        e = p - t * u,   e.x * e.x + e.y * e.y <= half * half,   half = W[c] / 2 / dx
//      Its OWNER is the c with the largest A, the first of equals.
//   2. THE CLOSURE: down the stack, receivers first, a cell under a floor is COVERED only if
//      its receiver is a river cell, a covered cell, a lake cell or base level. The others are
//      GIVEN BACK: they are hillside cells in this step. So the receiver of a river cell is
//      still never a hillside cell. A lake is not asked where it spills: in the study's worlds
//      at most 34 of 54 474 covered cells lay above one that spills to a hillside cell, and
//      what it lets through crossed 1 to 4 cells to the next river. No rock is lost.
//   3. Covered cells are river cells for the whole step: creep and landslides hand their rock
//      over to them, and gravel, rock layers and the ledger treat them as any other. In ONE
//      EROSION (sim/erosion.hpp) they take the A and N of their owner (owners_drainage): it
//      is the big river's water that cuts there, and with their own N they would drop rock as
//      if a trickle crossed them (the passes then rise from 6 to 22 a step). The routing,
//      FLUX and the drainage that is saved do not change.
// So the floor needs no share of a cell and no third field. The price is that the ground
// shows it only from about twice a cell's width on.
//
// THE NEW WIDTHS, after the erosion, for every river cell c with A[c] >= floor_least_area_m2,
// from the erosion's new ground h and the ground after uplift h_up:
//   W_C    = river_width_m(Q)                       the river's own (core/river_shape.hpp)
//   depth  = channel_depth_m(floor_bankfull_factor * Q)      when the bed is full
//   now    = (h_up - h) / dt                        how fast it cuts down
//   U'     = now  if the cell had no width (0, or a world without widths), else
//            keep * U + (1 - keep) * now,           keep = exp(-dt / floor_mean_yr)
//   W      = max(stored W, W_C)
//   d      = W / 2 + floor_wall_distance_m
//   rise   = (max(up(1) - h[c], 0) + max(up(-1) - h[c], 0)) / 2, with up(s) the ground h at
//            the place d from c at right angles to u, on the one side and on the other:
//              x = i[c] + s * (-u.y / |u| * d / dx),  y = j[c] + s * (u.x / |u| * d / dx),
//            in cells, held at the outermost centres, and between the four cells around it
//              (z00 * (1 - a) + z10 * a) * (1 - b) + (z01 * (1 - a) + z11 * a) * b
//            with a and b the parts of a cell in x and y past the lower left one of them,
//            which is at most the last but one in its row and column
//   wall   = max(depth, rise * (W / 2) / d)
//   hard   = the rock at the bed is hard (sim/geology.hpp) and the sediment is thinner than
//            the wall, both as the erosion left them
//   q_L    = the rate of hard or of soft rock * A   m^2 of rock a year, for each m of valley
//   B      = belt_depths * depth
//   X_s    = SETTLED(q_L, B, U'),  X = W - W_C
//   W'     = W_C + APPROACH(X, X_s, dt, q_L, B, wall)
// with products and quotients of a line taken from left to right.
//   SETTLED:  q_L / u * log1p(u * B / q_L),  u = max(U', floor_least_cut_m_per_yr)
//   APPROACH: X_s                                                 if X >= X_s, else
//             X_s + (X - X_s) * exp(-dt * q_L / (B * wall))
// Then a cell under a floor, covered or given back, stores its owner's W' and U' (its area is
// too small for a width of its own); a cell that lay under a lake at the step's start keeps
// what it had (0 in a world without widths); and every other cell stores 0.
//
// WHY SO:
//   - The wall is what a floor of this width cuts into a V-shaped valley, read at a distance
//     in metres, so the cell's size drops out: straight valleys give the same widths at cells
//     of 200, 100 and 50 m, along a row and along a diagonal.
//   - What one step cuts jumps from step to step, most of all in long ones; U is a mean.
//   - APPROACH is exact for the wall and the cut of the step, so the widths hardly depend on
//     its length. A floor narrows at once, and the ground it leaves stays as a terrace.
//   - The width stays with the ground, so a river that moves inside its floor finds it there,
//     in cells given back too. Many large rivers lie under shallow water for a while, and
//     would lose it without the rule for lakes.
//   - Widths act one step late, and move no rock: the ledger needs no term for them.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/channels.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/flow.hpp"
#include "sim/geology.hpp"

namespace lm {

inline constexpr double floor_least_area_m2 = 1e6;     // of a river with a floor: a choice
inline constexpr double floor_bankfull_factor = 5.0;   // a full river over the mean flow
inline constexpr double floor_wall_distance_m = 200.0;  // No source
inline constexpr double floor_mean_yr = 10'000.0;       // No source
inline constexpr double floor_least_cut_m_per_yr = 1e-12;  // keeps SETTLED finite

// The numbers of THE NEW WIDTHS.
struct FloorLaw {
    ValleyFloorConfig floors;  // all above 0
    double dt_yr = 0.0;        // above 0
};

// FLOOR CELLS.
struct FloorCells {
    static constexpr std::uint32_t none = 0xffffffff;
    // Of each cell under a floor, given back or not. Empty if no floor is wider than a cell.
    std::vector<std::uint32_t> owner;
    std::size_t covered = 0;
};

// FLOOR CELLS for the widths of the step's start (empty for none). Makes the covered cells
// river cells in `cells`, which find_river_cells made. All must be of the same grid and
// ground, which is not checked.
FloorCells cover_floors(const Field2D<double>& width_m, const DepressionFill& fill,
                        const FlowRouting& routing, const Drainage& drainage,
                        RiverCells& cells);

// The drainage of ONE EROSION: a covered cell's is its owner's, any other its own. river has
// the covered cells too, as cover_floors left it.
struct FloorDrainage {
    Field2D<double> area_m2;
    Field2D<std::uint32_t> upstream_cells;
};
FloorDrainage owners_drainage(const Drainage& drainage, const FloorCells& floors,
                              std::span<const std::uint8_t> river);

// SETTLED, metres: how much wider than the river its floor ends up. q_l and belt_m are above
// 0 (or belt_m is 0).
double settled_extra_m(double q_l_m2_per_yr, double belt_m, double cut_m_per_yr);

// APPROACH, metres: that extra width after dt_yr years.
double approach_extra_m(double extra_m, double settled_m, double dt_yr, double q_l_m2_per_yr,
                        double belt_m, double wall_m);

// The two fields of a world (sim/world.hpp).
struct FloorWidths {
    Field2D<double> width_m;
    Field2D<double> cut_m_per_yr;
};

// What THE NEW WIDTHS read of the erosion.
struct FloorGround {
    const Field2D<double>& h;
    const Field2D<double>& h_up;
    const Field2D<double>& bedrock;  // these three as the erosion left them
    const Field2D<double>& sediment;
    const Geology& geology;
};

// THE NEW WIDTHS from the old ones, which are both empty in a world without. river has one
// value per cell, with 1 for the river cells, covered ones or not.
FloorWidths grow_floors(const FloorLaw& law, const Field2D<double>& old_width_m,
                        const Field2D<double>& old_cut_m_per_yr, const FloorGround& ground,
                        const DepressionFill& fill, const FlowRouting& routing,
                        const Drainage& drainage, std::span<const std::uint8_t> river,
                        const FloorCells& floors);

}  // namespace lm
