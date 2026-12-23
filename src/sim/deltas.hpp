#pragma once

// Deltas (M4, S32): of what rivers, creep and slides bring to the sea, a share stays
// there, placed around each mouth, and the rest leaves the map. What a fan puts on the
// outlet cells, or has no sea left for, leaves too. All with the
// rules of IEEE double arithmetic (no fused multiply-add).
// tools/python/check_step.py is the second version.
//
// Volumes here are metres of height over one cell, as in FLUX (sim/erosion.hpp).
//
// SOURCES. The mouth cells are the sea cells of the water at the start of the
// step that are not outlet cells and have one of their 8 neighbours not sea
// (only they can receive anything). For each, V is
//   the flux that arrives there, from the final heights (q_in of FLUX; 0 if
//   erosion did not run),
//   then, for every contact of diffusion that moved material into the cell, -f
//   added to it with a plain sum, in the order the contacts are met
//   (sim/diffusion.hpp),
//   then what landslides bring to the cell, added the same way
//   (sim/landslides.hpp),
//   then, once, what creep and slides handed to the rivers that end there, if it is
//   not 0 (PASSING DOWN, sim/channels.hpp).
// In a step that carries THE LOAD (sim/channels.hpp) the order is another: V starts at 0,
// then creep, then landslides, each added as above, then, once and if it is not 0, the
// flux that arrives, which holds what was handed over.
// A mouth with V > 0 is a source. With V <= 0 (NEGATIVE FLUX, sim/erosion.hpp)
// nothing happens there, and V stays part of what left. What rivers, creep or
// slides bring straight to an outlet cell, sea or dry, leaves the map.
//
// THE SHARE (AF3). Of each source's V the sea keeps at most
//   K = kept_share * V,
// the volume its fan is built with, and B = V - K (the bypass) leaves the map at
// once. With kept_share = 1 K is V and B is 0. A source whose K is not above 0
// builds no fan.
//
// ORDER. Sources are filled one after another, by decreasing V, then by
// increasing cell index. Each sees the ground the earlier ones left.
//
// SHAPE. For a source at cell m and a shoreline radius R (any real number), the
// surface at distance d from m, with d = dx * sqrt(double(di * di + dj * dj)):
//   P(R, d) = sea_level_m + S * (R - d),  S = topset_slope if R >= d, else
//                                          foreset_slope
// Within R of the mouth it rises inland at the topset slope; beyond R it falls
// at the foreset slope. It is continuous and grows with R. A cell of ground z
// (bedrock + sediment, as it is when the source is filled) ENTERS at
//   E = d + (z - sea_level_m) / S,  S = topset_slope if z > sea_level_m, else
//                                    foreset_slope
// where P(E, d) = z. In a fan, z is the cell's FLOOR (FILL), which is its ground
// but for some outlet cells.
//
// ROUGHNESS (S41b). So that rivers on the new land do not follow the smooth
// cone in straight lines, SHAPE, FILL and DEPOSITS see each cell lowered by an
// offset of its own: wherever they say a cell's ground, or bedrock + sediment,
// it is z = (bedrock - o) + sediment, in this order, with
//   a = roughness * topset_slope * dx,   (left to right)
//   o = a * (2 * u - 1),  u = u64_to_unit_double(splitmix64_mix(cell index + 1))
// (core/rng.hpp), so o is in [-a, a). A cell filled to the surface P then lies
// at P + o. The offset depends on the cell alone: it is not stored, does not
// move with uplift or erosion, and does not add up over the steps. The volumes
// are those of DEPOSITS, so the ledger is unchanged. roughness = 0 gives a = 0
// and z the ground itself. Lake fills have no offsets.
//
// FILL. A fan covers only cells that were sea at the start of the step, reached
// from m through 8-neighbours it already covers. Events are taken in the order
// (R, kind, di * di + dj * dj, cell index), smallest first, where kind 0 is a
// SWITCH and kind 1 an ENTRY:
//   - first, the entry of m at R = E(m);
//   - a covered cell that is not an outlet cell queues each sea neighbour not
//     yet queued, with R = the larger of its E and the present R. An outlet cell
//     queues none: the fan does not spread along the map's edge from it;
//   - a cell is queued with its FLOOR: its ground, but for an outlet cell the
//     larger of its ground and the ground of the cell that queues it (the first
//     to reach it, not always the one straight inside). So the sea floor counts
//     as flat past the cell the fan came from: a deep edge cell, which never
//     fills, takes no more than one at that depth would. E, the jump and dep all
//     use the FLOOR for z;
//   - a cell covered while d > present R queues its switch at R = d, where it
//     goes from the foreset rate to the topset rate.
// The volume of the fan grows with R at the rate
//   foreset_slope * (cells at the foreset rate) + topset_slope * (the others),
// computed in this way from the two counts. With R_now the R of the last event
// taken and V_now the volume there (both start at m's entry with V_now = 0), the
// next event at R_next is taken only if
//   at = V_now + rate * (R_next - R_now)  <  K.
// Otherwise the fan ends at R* = R_now + (K - V_now) / rate. When an event is
// taken, R_now = R_next and V_now = at, and
//   - a switch moves its cell to the topset rate;
//   - an entry covers its cell, outlet cells like any other. If it was queued
//     later than its E (R_next > E), the cell is already below the surface, and the volume jumps by
//     jump = max(0, P(R_now, d) - z). If V_now + jump >= K, the fan ends at
//     R* = R_now, with this the LAST CELL, covered partly. Else V_now = V_now +
//     jump, and the cell queues its switch and its neighbours as above.
// Should no event remain, the fan is SHUT IN (AF3) and ends at R* = R_now: it has
// covered all the sea it can reach, every covered cell is at the topset rate, and
// every way on ends at an outlet cell. What is left of K then leaves the map
// (DEPOSITS). So the fan ends at its own flat top, which is as high above the sea as
// the topset slope makes it over the sea it covered, whatever the river brings, and
// does not depend on the cell size. Before AF3 the rest raised all its cells evenly,
// without limit. A fan always has an outlet cell to leave through: sea is what an
// outlet cell reaches through sea cells (sim/depressions.hpp).
//
// DEPOSITS. Over the covered cells in the order they were covered,
//   dep = max(0, P(R*, d) - z),  but 0 for the LAST CELL,
// and sum = the compensated sum (core/ledger.hpp) of dep over all of them, in
// that order. With rest = K - sum,
//   in a SHUT IN fan with rest > 0, rest leaves the map and no dep changes;
//   else rest goes to one cell, dep = max(0, dep + rest): the LAST CELL if there is
//   one and rest >= 0, else, of the cells that are not outlet cells, the one with the
//   largest dep (the lowest index on ties). m is such a cell.
// Then, over the covered cells in the same order:
//   an outlet cell's dep leaves the map: export = the compensated sum of them, its
//   ground unchanged, and then of the rest of a SHUT IN fan, if it leaves;
//   every other cell does sediment = sediment + dep.
// What the fan keeps is K - export. So but for a SHUT IN fan's rest, export is what
// the fan's surface holds over the edge cells it covers above their FLOOR, and
// nothing is counted for ground beyond the map.
//
// A cell raised above sea level is land at the next step. Sea cut off from the
// outlets by a delta is a lake at the next fill. The distance is the straight
// line, so land in front of a mouth casts no shadow beyond its own cells.
//
// ROUNDING, for the rock ledger (sim/evolution.hpp), for each source: half the
// spacing of doubles at each sum into V after the first; 4u * V (u = 2^-53: the
// compensated sums, and the sums behind the ledger's terms); at rest, and at the
// dep it was added to, if any; and at each new sediment. Rounding K costs nothing:
// the ledger takes K - export off its outputs, and the same K is laid down. B is
// reported only, off by half its spacing.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/depressions.hpp"

namespace lm {

namespace detail {

// One event of FILL.
struct FanEvent {
    double r;
    double floor;  // of an entry: the z its cell counts with
    std::uint64_t dist2;
    std::uint32_t cell;
    int kind;  // ordered before dist2; placed last to keep the event small
};

}  // namespace detail

// The working space of fill_deltas. find_river_mouths makes it large enough for
// any fan, so that nothing is allocated once a step has begun to change the world.
struct FanSpace {
    std::vector<std::uint8_t> is_queued;  // one per cell, all 0 between fans
    std::vector<std::uint32_t> queued;
    std::vector<std::uint32_t> covered;
    std::vector<double> floor;    // of the covered cells
    std::vector<double> deposit;  // of the covered cells
    std::vector<detail::FanEvent> events;  // a heap, at most one per queued cell
    std::vector<std::size_t> order;        // the sources, as indices into cells
};

// The mouth cells in increasing index and the V of each, m.
struct RiverMouths {
    std::vector<std::uint32_t> cells;
    std::vector<double> volume_m;
    double rounding_m = 0.0;  // of the sums into volume_m
    FanSpace space;

    // Adds v to the V of the cell, if it is a mouth cell.
    void add(std::size_t cell, double v);
};

// The mouth cells of the fill of the ground at the start of a step, with V = 0.
// Throws std::invalid_argument for 2^32 cells or more.
RiverMouths find_river_mouths(const DepressionFill& fill, const BoundaryConfig& boundary);

struct DeltaFill {
    double placed_m3 = 0.0;    // what the fans keep
    double export_m3 = 0.0;    // what fans put on outlet cells, and what shut-in
                               // fans had no sea left for, off the map
    double bypass_m3 = 0.0;    // the B of THE SHARE, off the map without a fan
    double rounding_m3 = 0.0;  // ROUNDING, m^3
    std::size_t sources = 0;
    std::size_t shut_in = 0;  // fans that ended SHUT IN
    // The largest |rest| / K of any fan without a LAST CELL that was not SHUT IN.
    // Rounding only, so far below 1: a test holds it.
    double largest_rest = 0.0;
};

// ORDER, FILL and DEPOSITS: raises the sediment of the sea cells. mouths.cells
// holds sea cells that are not outlet cells, as find_river_mouths gives them
// (not checked). fill is that
// of the ground at the start of the step; bedrock is read only. Throws
// std::invalid_argument for grids that differ, slopes that are not finite and
// positive, a roughness that is not finite and 0 or more and a kept_share outside 0
// to 1. offsets, for tests
// that turn them with the ground, replaces the o of ROUGHNESS cell by cell.
DeltaFill fill_deltas(RiverMouths& mouths, const DepressionFill& fill,
                      const BoundaryConfig& boundary, const DeltaConfig& delta,
                      const Field2D<double>& bedrock, Field2D<double>& sediment,
                      const Field2D<double>* offsets = nullptr);

}  // namespace lm
