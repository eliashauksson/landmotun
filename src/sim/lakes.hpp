#pragma once

// Lakes fill (M4, S30): what reaches a lake stays in it, up to the volume that
// is left, and the rest leaves at the spill. It fills level, or, where the caller asks
// for it, with a fan at each inlet (S54). All with the rules of IEEE double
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
// (sim/uplift.hpp), below 0 where the ground sinks. Lake cells move with the ground
// under them, and the water surface of a lake moves with its exit. An exit that is a
// dry outlet cell never rises, so the water of such a lake stays, or sinks with it.
// With x the exit of the cell's group:
//   top[c]  = filled[c] + rise(x)
//   h_up[c] = ground[c] + rise(c),  the ground at the start of the step, raised
//   room[c] = max(0, top[c] - h_up[c])
// With no rise that is the lake depth. Where the map makes the lake bed rise
// faster than its exit, the room shrinks (down to 0); where it rises slower,
// or sinks faster, the room grows. The capacity of a group is the sum of the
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
// INFLOW, only in a step with fans: one that carries THE LOAD (sim/channels.hpp) with
// [delta] lake_topset_slope at min_delta_slope or more (sim/evolution.hpp). For each lake
// cell c, from q_in, h_up, h and handed of the FLUX of the final heights
// (sim/erosion.hpp), V[c] starts at 0.0 and, for each neighbour d of c that is not a lake
// cell and has c as its receiver, in increasing cell index, does
//   V[c] = V[c] + (q_in[d] + ((h_up[d] - h[d]) + handed[d]))
// So V is what the cell gets from cells that are no lake. Over a group it adds up to what
// `river` was taken from, before the capacity limited that.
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
//             not left a rounding below its exit. An exit that sinks to within a
//             few cm of 0 m from much higher can lie further above top, in these
//             small spacings; that lake stays, about 1e-15 m deep.
//             When it did change,
//             the lake follows it, as it does for erosion (a lake's level follows
//             its spill one step late).
// Every lake cell of a group rises by the same fraction of its room, so a lake that fills
// so, level, never rises above its water surface (up to rounding).
//
// In a step with fans, FANS and then LEVEL FILL take the place of what a group's cells do
// above. What the group keeps and what leaves is as above: kept = creep, or remaining if
// creep >= remaining, and never more than the room under the water in one step. But fans
// may stand above the water, so the last of a lake's water takes more steps to fill.
//
// FANS. The sources of a group with river > 0 are its cells with V > 0, by decreasing V,
// then by increasing cell index. With
//   total = the compensated sum of their V, in that order;  share = river / total
// each source in turn builds a fan of volume V * share by the rules of sim/fan.hpp, with
// the lake's topset slope and the foreset slope of the deltas, a kept share of 1 and
// roughness 0. Its basin is the cells of the group, with L = top (the same in all of
// them). Each fan sees the ground the earlier ones left. placed is the compensated sum of
// what each fan kept: a SHUT IN fan leaves its rest over (two pools that spill at one exit
// are one group, and the fan cannot leave its own). A group without a source, or with
// river 0, has placed = 0.
//
// LEVEL FILL, of the ground after the fans:
//   rest    = river - placed
//   level   = kept + max(0, rest)
//   room[c] = max(0, top[c] - (bedrock[c] + sediment[c])), which takes the place of ROOM's
//   open    = the compensated sum of these over the group, in increasing cell index
//   if level >= open: the group is full: its open water is filled to the top. Each cell
//                     with room > 0 takes what a full group's cells take above, the nudge
//                     to the exit's ground included, and level - open leaves (rounding
//                     only: it is taken off the creep that was kept).
//   else:             each cell with room > 0 does d = (level / open) * room[c],
//                     sediment = sediment + d.
// level comes from the capacity and open from the layers as they now are, a rounding
// apart. So a group that got all it has room for can end a rounding short of full, and is
// then a lake that deep at the next fill, which fills it.
//
// ROUNDING, for the rock ledger (sim/evolution.hpp). What a group takes is
// river + kept; what its cells gain differs from that by at most
//   u * (5 * (river + kept) + 2 * creep)   (the capacity's compensated sum,
//   its quotient, and the creep's sum), u = 2^-53, and, for each lake cell that
//   gained, half_spacing(d) and half_spacing(its new sediment), and in a full
//   group also the amount the sediment was raised above sediment + room.
//   The part of FLUX that adds to pending, takes the rest and adds that to
//   q_in[x] is in ROUNDING of sim/erosion.hpp.
// In a step with fans, for each group with capacity > 0, also: ROUNDING of each of its fans
// (sim/fan.hpp); 4u * river (their volumes and placed); half the spacing at rest and at
// level; max(0, -rest), what the fans placed beyond river; and 5u * level (open, its
// quotient and level - open).

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/field2d.hpp"
#include "core/ledger.hpp"
#include "sim/depressions.hpp"
#include "sim/fan.hpp"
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
    // The groups with fans, in increasing index, of a step with fans: working space of FANS.
    struct Sources {
        std::size_t next;  // in the order of FANS: the first source without its fan yet
        std::size_t end;
        double share = 0.0;
        FanTotals totals;
    };
    std::vector<Sources> sources;
    // The V of INFLOW of each of cells, m, which erode_and_deposit finds. Empty in a step
    // without fans; make_room_for_fans asks for it.
    std::vector<double> inflow;

    bool empty() const { return exit.empty(); }
    bool has_fans() const { return !inflow.empty(); }
    bool is_lake(std::size_t c) const { return slot[c] >= 0; }
    bool is_exit(std::size_t c) const { return slot[c] < none; }
    std::size_t group_of_exit(std::size_t c) const { return static_cast<std::size_t>(-2 - slot[c]); }
};

// The groups of the ground at the start of a step (metres), whose fill and
// routing are given, for a step with the given rises, below 0 where ground sinks. Throws
// std::invalid_argument for fields on different grids or 2^31 cells or more.
LakeGroups find_lake_groups(const Field2D<double>& ground, const DepressionFill& fill,
                            const FlowRouting& routing, const CellRise& rise);

// Makes this a step with fans: room for INFLOW, for the sources and for a fan over any of
// the groups, so that FANS allocates nothing for them. space.marks is the caller's.
void make_room_for_fans(LakeGroups& groups, FanSpace& space);

struct LakeFill {
    double river_m3 = 0.0;    // what rivers brought and the lakes kept, handed rock too
    double creep_m3 = 0.0;    // what creep and debris brought and the lakes kept
    double excess_m3 = 0.0;   // of that, what did not fit and leaves
    double rounding_m3 = 0.0; // ROUNDING, m^3
    std::size_t full_groups = 0;  // groups that ended full
};

// The slopes of FANS, no unit, each at least min_delta_slope, and the working space, which
// make_room_for_fans has seen.
struct LakeFanLaw {
    double topset_slope;
    double foreset_slope;
    FanSpace& space;
};

// FILLING: raises the sediment of the lake cells by what the groups took (river)
// and were given (creep). bedrock is read only. Changes nothing for no groups. With fans,
// by FANS and LEVEL FILL from groups.inflow; groups.room is then the room the fans left.
// Throws std::invalid_argument, before anything changes, for fans without one inflow per
// lake cell or with space of another grid.
LakeFill fill_lakes(LakeGroups& groups, const Field2D<double>& bedrock,
                    Field2D<double>& sediment, const LakeFanLaw* fans = nullptr);

}  // namespace lm
