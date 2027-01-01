#pragma once

// A fan (M4, S32): the rock that arrives at one cell of a BASIN, laid down around it
// with a gently sloping top and a steeper front. The basin is a set of cells and a
// water level L. For the deltas (sim/deltas.hpp) it is the cells that were sea at the
// start of the step, with L the level of the fill's sea; some of them are outlet cells. For
// the fans in lakes (FANS, sim/lakes.hpp) it is the cells of one group, with L their top; none
// of them is an outlet cell. A delta's fan can go on over LAND beside its basin (THE
// BACKFILL). All with the rules of IEEE double arithmetic (no fused multiply-add).
// tools/python/check_step.py is the second version.
//
// Volumes here are metres of height over one cell, as in FLUX (sim/erosion.hpp).
// A fan is built with a volume K at a cell m of the basin that is not an outlet cell,
// its source.
//
// SHAPE. For a source at cell m and a shoreline radius R (any real number), the
// surface at distance d from m, with d = dx * sqrt(double(di * di + dj * dj)):
//   P(R, d) = L + S * (R - d),  S = topset_slope if R >= d, else foreset_slope
// Within R of the source it rises towards it at the topset slope; beyond R it falls
// at the foreset slope. It is continuous and grows with R. A cell of ground z
// (bedrock + sediment, as it is when the fan is built) ENTERS at
//   E = d + (z - L) / S,  S = topset_slope if z > L, else foreset_slope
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
// and z the ground itself. The fans in lakes have roughness 0.
//
// FILL. A fan covers only cells of the basin, reached from m through 8-neighbours
// it already covers. Events are taken in the order
// (R, kind, di * di + dj * dj, cell index), smallest first, where kind 0 is a
// SWITCH and kind 1 an ENTRY:
//   - first, the entry of m at R = E(m);
//   - a covered cell that is not an outlet cell queues each neighbour in the basin
//     not yet queued, with R = the larger of its E and the present R. An outlet cell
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
// covered all of the basin it can reach, every covered cell is at the topset rate, and
// every way on ends at an outlet cell or at the basin's edge. What is left of K is then
// not laid down (DEPOSITS). So the fan ends at its own flat top, which is as high above
// the water as the topset slope makes it over the cells it covered, whatever arrives,
// and does not depend on the cell size. Before AF3 the rest raised all its cells evenly,
// without limit.
//
// DEPOSITS. Over the covered cells in the order they were covered,
//   dep = max(0, P(R*, d) - z),  but 0 for the LAST CELL,
// and sum = the compensated sum (core/ledger.hpp) of dep over all of them, in
// that order. With rest = K - sum,
//   in a SHUT IN fan with rest > 0, rest is not laid down and no dep changes;
//   else rest goes to one cell, dep = max(0, dep + rest): the LAST CELL if there is
//   one and rest >= 0, else, of the cells that are not outlet cells, the one with the
//   largest dep (the lowest index on ties). m is such a cell.
// Then, over the covered cells in the same order:
//   an outlet cell's dep leaves the map: export = the compensated sum of them, its
//   ground unchanged, and then of the rest of a SHUT IN fan, if it is not laid down;
//   every other cell does sediment = sediment + dep.
// What the fan keeps is K - export. So but for a SHUT IN fan's rest, export is what
// the fan's surface holds over the edge cells it covers above their FLOOR, and
// nothing is counted for ground beyond the map.
//
// THE BACKFILL (S65a). For the deltas of a step in which the sea rises (sim/deltas.hpp)
// FILL takes one more kind of cell: LAND, every cell that at the start of the step is neither
// base level nor under a lake. It is queued from any covered cell that is not an outlet cell
// and entered at its own E, like a cell of the basin, so only land below the fan's surface is
// covered, and SHAPE, ROUGHNESS and DEPOSITS treat it like any other. A covered LAND cell
// queues its neighbours like any other cell but for the outlet cells: their FLOOR takes the
// sea floor beside them as flat, which land's height is not. And the fan's end is another:
// it is also SHUT IN, with R* = R_now, as soon as
//   no cell of the basin is queued and not yet covered,
//   no covered cell is at the foreset rate, and
//   the next event, then the entry of a LAND cell, has R_next > R_now
// (asked before that event is looked at). So a full bay still ends at its flat top, and no
// fan climbs the hills around it. Without LAND the first two mean that no event remains.
//   Why: a sea that rises by 12 m in a step drowns the lower end of a valley, and the delta
// fills it to a few metres above the new sea. Where it stopped at the new shoreline, it
// dammed the river's bed and the low ground behind it, and hundreds of ponds came and went
// from step to step. A real river builds up its bed behind its delta. While the sea stands,
// the same rule makes ponds, as the fans keep damming small rivers beside them (the trial,
// docs/plans/s65a-plan.md), so it holds in no other step.
//
// The distance is the straight line, so land in front of a source casts no shadow
// beyond its own cells.
//
// ROUNDING of one fan, for the rock ledger (sim/evolution.hpp): 4u * V (u = 2^-53: the
// compensated sums, and the sums behind the ledger's terms), with V the volume that K is
// a share of; and half the spacing of doubles at rest, at the dep it was added to, if
// any, and at each new sediment.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/ledger.hpp"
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

// The working space of fans.
struct FanSpace {
    std::vector<std::uint8_t> is_queued;  // one per cell of the map, all 0 between fans
    std::vector<std::uint32_t> queued;
    std::vector<std::uint32_t> covered;
    std::vector<double> floor;    // of the covered cells
    std::vector<double> deposit;  // of the covered cells
    std::vector<detail::FanEvent> events;  // a heap, at most one per queued cell
    std::vector<std::size_t> order;  // the caller's sources, as indices into its cells

    // Makes room for a fan of that many cells, so that nothing is allocated once a
    // step has begun to change the world. is_queued and order are the caller's.
    void fit(std::size_t cells);
};

// The running totals of fans, in metres of height over one cell.
struct FanTotals {
    CompensatedSum placed_m;  // what the fans keep, K - export
    CompensatedSum export_m;
    CompensatedSum bypass_m;  // the B of THE SHARE (sim/deltas.hpp)
    std::size_t shut_in = 0;
    double rounding_m = 0.0;  // ROUNDING: a bound, so a plain sum is enough
    // The largest |rest| / K of any fan without a LAST CELL that was not SHUT IN.
    double largest_rest = 0.0;
};

// Builds fans one at a time, each on the ground the earlier ones left. The arguments
// must outlive it; their grids and the numbers of delta are not checked.
class Fan {
public:
    // The basin is the sea of fill, with the outlet cells of boundary, and with backfills
    // the fan goes on over LAND. offsets, if not null, replaces the o of ROUGHNESS cell by
    // cell.
    Fan(const DepressionFill& fill, const BoundaryConfig& boundary, const DeltaConfig& delta,
        const Field2D<double>& bedrock, Field2D<double>& sediment,
        const Field2D<double>* offsets, bool backfills, FanSpace& space);
    // The basin is the cells c with slot[c] == group, none of them an outlet cell, with
    // L = level_m. slot has one value per cell.
    Fan(std::span<const std::int32_t> slot, std::int32_t group, double level_m,
        const DeltaConfig& delta, const Field2D<double>& bedrock, Field2D<double>& sediment,
        FanSpace& space);

    // THE SHARE (sim/deltas.hpp), FILL and DEPOSITS for a volume v at cell m.
    void place(std::uint32_t m, double v, FanTotals& totals);

private:
    // All but the basin.
    Fan(const DeltaConfig& delta, const Field2D<double>& bedrock, Field2D<double>& sediment,
        FanSpace& space);

    std::uint64_t dist2(std::uint32_t c) const;
    double distance(std::uint64_t d2) const;
    double offset(std::uint32_t c) const;  // the o of ROUGHNESS
    double ground(std::uint32_t c) const;  // the z of ROUGHNESS
    double surface(double r, double d) const;
    double entry_radius(double z, double d) const;  // the E of SHAPE
    bool in_basin(std::uint32_t c) const;
    bool on_land(std::uint32_t c) const;  // LAND of THE BACKFILL; none without it
    bool outlet(std::uint32_t c) const;
    void push_event(const detail::FanEvent& event);
    void queue_entry(std::uint32_t c, double floor, double r_now);
    std::size_t queue_neighbours(std::uint32_t c, double r_now);
    void grow(std::uint32_t source, double kept);
    void deposit(double v, double kept, FanTotals& totals);

    // Of the sea; null in a lake.
    const DepressionFill* fill_ = nullptr;
    const BoundaryConfig* boundary_ = nullptr;
    std::span<const std::int32_t> slot_;  // empty: the basin is the sea
    std::int32_t group_ = 0;
    double level_m_ = 0.0;  // the L of SHAPE
    bool backfills_ = false;

    const DeltaConfig& delta_;
    const Field2D<double>& bedrock_;
    Field2D<double>& sediment_;
    const Field2D<double>* offsets_ = nullptr;
    double amplitude_m_;

    FanSpace& space_;
    std::uint32_t width_;
    std::uint32_t source_i_ = 0;
    std::uint32_t source_j_ = 0;
    bool partial_last_ = false;  // whether there is a LAST CELL
    bool shut_in_ = false;
    double r_end_ = 0.0;  // R*
};

}  // namespace lm
