#pragma once

// Lakes fill (M4, S30): what reaches a lake stays in it, up to the volume that
// is left, and the rest leaves at the spill. All with the rules of IEEE double
// arithmetic (no fused multiply-add). tools/python/check_step.py is the second
// version.
//
// GROUPS. A lake cell is a cell with lake_depth > 0. Following receivers from a
// lake cell, the path stays on lake cells of one lake (neighbouring lake cells
// have the same water surface) and leaves them at a first cell that is not a
// lake cell: the EXIT of the cell. The lake cells with the same exit are a
// group, and the group is the unit that fills. For a lake with one spill that
// is the whole lake. A lake with two exits (an exact tie of two passes, or a
// flat left at the lake's level) is two groups, which fill separately: with one
// pool for both, what each exit gets would depend on the order of the stack,
// which the second version does not use. An exit is a cell that is not a lake
// cell and is the receiver of a lake cell; it may be a dry cell or an outlet
// cell (base level); a lake cell never touches the sea (it would be sea).
//
// ROOM and CAPACITY. rise(k) is the RISE of cell k in the step, m
// (sim/uplift.hpp). Lake cells rise with the ground under them, and the water
// surface of a lake whose exit is not base level rises with its exit, while one
// whose exit is base level stays. With x the exit of the cell's group:
//   top[c]  = filled[c] + rise(x)   if the exit is not base level, else filled[c]
//   h_up[c] = ground[c] + rise(c),  the ground at the start of the step, raised
//   room[c] = max(0, top[c] - h_up[c])
// With no rise that is the lake depth. Where the map makes the lake bed rise
// faster than its exit, the room shrinks (down to 0); where it rises slower,
// the room grows. The capacity of a group is the sum of the
// room of its cells, added with a compensated sum (core/ledger.hpp) in
// increasing cell index.
//
// RIVER CAPTURE, part of FLUX (sim/erosion.hpp). A lake cell neither erodes nor
// takes sediment, so it passes on what arrives. Where a lake cell's receiver is
// not a lake cell, that is, at the exit x, what the lake cells pass on is not
// added to q_in[x] but to pending, in the order FLUX adds donors (decreasing
// index), starting from 0. When the walk reaches x, after all its donors:
//   taken = min(max(pending, 0.0), capacity)
//   q_in[x] = q_in[x] + (pending - taken)
// so the dry donors come first and the rest of the lake's flux last, once. This
// also holds where x is a root (a lake spilling to an outlet cell), before what
// reaches the root is read. `river` holds, for each group, the taken of the last
// FLUX, which for the account is that of the final heights. In a step that carries THE
// LOAD (sim/channels.hpp) that flux holds what creep and slides handed to the rivers
// above the lake. In any other step with river cells, PASSING DOWN (sim/channels.hpp)
// then brings the lake what creep and slides handed to the rivers above it: the lake
// takes it up to the capacity that is left, and adds it to `river`.
//
// CREEP. diffuse_hillslope (sim/diffusion.hpp), given the groups, adds to
// `creep` of the group of a lake cell the flux -f of every contact where f < 0,
// with a compensated sum, in the order the contacts are met. Landslides then add
// their debris to the same sum (sim/landslides.hpp), so `creep` below, and in
// the report, is both. Creep into other
// fixed cells leaves, as before.
//
// FILLING, once, when rivers, diffusion, landslides and PASSING DOWN are done, for each
// group with capacity > 0:
//   remaining = capacity - river
//   if creep >= remaining:  kept = remaining,  fraction = 1,  the group is full
//   else:                   kept = creep,
//                           fraction = min(1, (river + kept) / capacity)
//   (a fraction of 1 makes it full too). Creep above remaining leaves.
// A group with fraction 0 does nothing. Otherwise each of its lake cells takes
// into sediment:
//   not full: d = fraction * room[c];  sediment = sediment + d
//   full:     sediment = sediment + room[c], and then, so that the cell is not
//             below the water, sediment is raised until bedrock + sediment >= top[c]:
//             while bedrock + sediment < top: s = max(nextafter(s, +inf),
//             s + (top - (bedrock + sediment))). The next fill would otherwise
//             find a lake a rounding error deep, which is drawn as water and
//             never erodes. When the exit's ground did not change in the
//             step, a full group is no lake at the next fill. Where the exit's
//             ground (bedrock + sediment, as stored) lies above top by at most
//             exit_nudge_ulps spacings of top (uplift adds to the two layers in
//             another order than top does), that ground is the top: the lake is
//             not left a rounding below its exit. When it did change,
//             the lake follows it, as it does for erosion (a lake's level follows
//             its spill one step late).
// Every lake cell of a group rises by the same fraction of its room, so a lake
// never rises above its water surface (up to rounding).
//
// ROUNDING, for the rock ledger (sim/evolution.hpp). What a group takes is
// river + kept; what its cells gain differs from that by at most
//   u * (5 * (river + kept) + 2 * creep)   (the capacity's compensated sum,
//   its quotient, and the creep's sum), u = 2^-53, and, for each lake cell that
//   gained, half_spacing(d) and half_spacing(its new sediment), and in a full
//   group also the amount the sediment was raised above sediment + room.
//   The part of FLUX that adds to pending, takes the rest and adds that to
//   q_in[x] is in ROUNDING of sim/erosion.hpp.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/field2d.hpp"
#include "core/ledger.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/uplift.hpp"

namespace lm {

// How many spacings above its top a lake is raised to meet its exit (FILLING).
inline constexpr double exit_nudge_ulps = 8.0;

struct LakeGroups {
    // One value per cell, or empty if the ground has no lake cell. A lake cell
    // holds the index of its group (>= 0), an exit holds -2 - its group, any
    // other cell holds `none`.
    static constexpr std::int32_t none = -1;
    std::vector<std::int32_t> slot;

    // One value per group.
    std::vector<std::uint32_t> exit;          // the exit cell
    std::vector<std::uint8_t> exit_is_base;   // 1 if the exit is a base-level cell
    // Where in the stack the group's first lake cell is. It increases, and lies in the
    // same of the PIECES OF THE STACK (sim/flow.hpp) as the group's cells and exit.
    std::vector<std::uint32_t> first_at;
    std::vector<double> capacity;             // m, the sum of the room of its cells
    std::vector<double> pending;              // working space of FLUX
    std::vector<double> river;                // what FLUX and PASSING DOWN took, m
    std::vector<CompensatedSum> creep;        // what creep and debris gave, m

    // The lake cells in increasing index, and the room and the top (water
    // surface) of each.
    std::vector<std::uint32_t> cells;
    std::vector<double> room;
    std::vector<double> top;

    bool empty() const { return exit.empty(); }
    bool is_lake(std::size_t c) const { return slot[c] >= 0; }
    bool is_exit(std::size_t c) const { return slot[c] < none; }
    std::size_t group_of_exit(std::size_t c) const { return static_cast<std::size_t>(-2 - slot[c]); }
};

// The groups of the ground at the start of a step (metres), whose fill and
// routing are given, for a step with the given rises, each >= 0. Throws
// std::invalid_argument for fields on different grids or 2^31 cells or more.
LakeGroups find_lake_groups(const Field2D<double>& ground, const DepressionFill& fill,
                            const FlowRouting& routing, const CellRise& rise);

struct LakeFill {
    double river_m3 = 0.0;    // what rivers brought and the lakes kept, handed rock too
    double creep_m3 = 0.0;    // what creep and debris brought and the lakes kept
    double excess_m3 = 0.0;   // of that, what did not fit and leaves
    double rounding_m3 = 0.0; // ROUNDING, m^3
    std::size_t full_groups = 0;  // groups that ended full
};

// FILLING: raises the sediment of the lake cells by what the groups took (river)
// and were given (creep). bedrock is read only. Changes nothing for no groups.
LakeFill fill_lakes(const LakeGroups& groups, const Field2D<double>& bedrock,
                    Field2D<double>& sediment);

}  // namespace lm
