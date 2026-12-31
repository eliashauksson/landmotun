#pragma once

// Drainage area, discharge and the water ledger, from the routing of
// sim/flow.hpp. The rules below fix the three fields bit for bit.
//
// UPSTREAM CELLS. count[k] is the number of cells whose water passes through
// cell k, k itself included. Every count starts at 1. The stack is walked
// backwards, and each cell k that is not its own receiver adds count[k] to
// count[receiver[k]]. Roots add nothing, so none counts itself twice. Counts
// are integers, so no result here depends on the order of an addition. The walk runs
// the PIECES OF THE STACK (sim/flow.hpp) on several threads.
//
// DRAINAGE AREA, m^2:  area[k] = double(count[k]) * (dx * dx)
// One rounding of the exact count, for any dx. Adding up dx * dx along the
// stack would round differently where dx * dx is not exact.
//
// DISCHARGE, m^3/s:  discharge[k] = area[k] * (rain_m_per_yr / seconds_per_year)
// with seconds_per_year of core/units.hpp. Rain is the same everywhere and all
// of it runs off: there is no evaporation or infiltration until M6. Lakes are
// full, so in this steady state they store nothing new.
//
// WATER LEDGER, a steady state in m^3/s:
//   inputs   rain on every cell, (rain_m_per_yr / seconds_per_year) * (dx * dx)
//   outputs  the discharge of every root, which are the base-level cells:
//            sea cells, and the other outlet cells
//   storage  none
// The two sides are added up separately: the inputs do not use the counts, so a
// cell that fails to reach a root shows up in the residual. Both sums take the
// cells in index order.

#include <cstdint>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/units.hpp"
#include "core/ledger.hpp"
#include "core/snapshot.hpp"
#include "core/timer.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"

namespace lm {

struct World;  // sim/world.hpp

// The fields are on the grid of the routing they came from.
struct Drainage {
    Field2D<std::uint32_t> upstream_cells;  // count, see UPSTREAM CELLS
    Field2D<double> area_m2;                // drainage area
    Field2D<double> discharge_m3_s;
    Ledger water;  // m^3/s
    // The two parts of the ledger's outputs, m^3/s: what leaves at sea cells,
    // and at the other outlet cells.
    double to_sea_m3_s = 0.0;
    double off_edges_m3_s = 0.0;
};

// fill and routing must be those of the same ground and boundary: only their
// grids are checked. Throws std::invalid_argument for grids that differ, an
// empty routing, one with 2^32 cells or more, or without one stack entry per
// cell, or a rain rate that is negative or not finite.
Drainage accumulate_drainage(const FlowRouting& routing, const DepressionFill& fill,
                             double rain_m_per_yr);

// All the water of one ground: its fill, routing and drainage.
struct GroundWater {
    BoundaryConfig boundary;     // the edges it was computed with
    double rain_m_per_yr = 0.0;  // and the rain; the sea's level is fill.sea_level_m
    DepressionFill fill;
    FlowRouting routing;
    Drainage drainage;

    // m^3/s from each m^2 of drainage area (DISCHARGE).
    double discharge_per_m2() const { return rain_m_per_yr / seconds_per_year; }
};

// fill_and_route and accumulate_drainage of ground (metres) with the sea at level_m, which
// throw what those do. Appends the times of "fill", "routing", "order" and "drainage" to
// timings; the first runs beside the next two.
GroundWater ground_water(const Field2D<double>& ground, const BoundaryConfig& boundary,
                         double level_m, double rain_m_per_yr, std::vector<Timing>& timings);

// The water of a world on its ground, `ground` = world.elevation(): with its own rain, and its
// sea at the level of its time. A step takes the level at its end instead (sim/evolution.hpp).
GroundWater water_of(const World& world, const Field2D<double>& ground,
                     const BoundaryConfig& boundary, std::vector<Timing>& timings);

// Appends the fields "drainage_area_m2" and "discharge_m3_s" to a snapshot of
// the same grid, else std::invalid_argument. They are records, for tools that
// read snapshots: drainage follows from the ground, the boundary and the rain,
// and world_from_snapshot ignores them.
void add_drainage_fields(Snapshot& snapshot, const Drainage& drainage);

}  // namespace lm
