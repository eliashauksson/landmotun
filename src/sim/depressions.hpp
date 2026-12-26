#pragma once

// Boundaries, sea and depression filling: the water surface of terrain on
// which every depression is full. Without evaporation (M6), lakes are always
// full to the height where they spill.
//
// NEIGHBOURS. Every rule below connects each cell to its 8 neighbours,
// diagonals included. Edges do not wrap around.
//
// OUTLET CELLS. A cell on an outlet edge is an outlet cell. A corner cell is
// one if either of its two edges is an outlet. Water leaves the map only at
// outlet cells; nothing crosses a closed edge.
//
// SEA. A cell is sea if its height is at or below the level of the sea and it is
// connected to an outlet cell through cells that are all at or below
// the level. Ground below it that is cut off from them is not sea:
// it fills as a lake. The level comes from the caller: a step takes that of THE
// LEVEL OF A STEP (sim/evolution.hpp), and a saved world's water is found at
// sea_level_at (core/sea_level.hpp) of its time.
//
// BASE LEVEL. Sea cells and outlet cells. Their water surface is fixed: the
// level on sea, the ground itself on the other outlet cells. M3's erosion is
// to hold these cells fixed.
//
// FILLED SURFACE. On base-level cells, as above. Elsewhere, the lowest height
// to which water must rise, at that cell, to reach a base-level cell: over all
// paths from the cell to base level, the smallest value of the highest ground
// on the path (the cell itself included). So filled >= z on every cell, and
// filled is above the level on every cell that is not sea.

#include <cstddef>
#include <cstdint>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/snapshot.hpp"

namespace lm {

// Whether cell (i, j) of an nx x ny grid is an outlet cell. i, j must be
// inside the grid.
bool is_outlet_cell(int nx, int ny, int i, int j, const BoundaryConfig& boundary);
// The same for the cell of index c.
bool is_outlet_cell(int nx, int ny, std::uint32_t c, const BoundaryConfig& boundary);

// All four fields are on the grid of the terrain they came from.
struct DepressionFill {
    Field2D<double> filled;  // water surface, metres: the FILLED SURFACE above
    // Depth of lake water, metres, >= 0: filled - z, but 0 on sea cells, since
    // sea is not a lake. A cell is part of a lake where this is above 0.
    Field2D<double> lake_depth;
    Field2D<std::uint8_t> sea;         // 1 on sea cells, else 0
    Field2D<std::uint8_t> base_level;  // 1 on base-level cells, else 0
    double sea_level_m = 0.0;          // the level SEA was found with

    // Whether cell k is a base-level cell or a lake cell. filled is then its
    // water surface (the ground on a dry outlet cell). Erosion, diffusion
    // and landslides leave such cells alone and measure their neighbours
    // against filled.
    bool holds_level(std::size_t k) const {
        return base_level.values()[k] != 0 || lake_depth.values()[k] > 0.0;
    }
};

// Fills the depressions of the ground surface z (metres), with the sea at level_m, by
// the flood of sim/neighbours.hpp (after Barnes, Lehman & Mulla 2014). Heights are
// compared and copied exactly, with no epsilon, so lakes are flat; a routing surface that
// drains them is a separate step. At least one edge of boundary should be an
// outlet: with none, there is no base level and this throws. Also throws
// std::invalid_argument for an empty field, one with 2^32 cells or more, or a
// height that is not finite. The default level is for the tests' grounds: the program
// always gives it.
DepressionFill fill_depressions(const Field2D<double>& z, const BoundaryConfig& boundary,
                                double level_m = 0.0);

struct LakeSummary {
    std::size_t cells = 0;  // cells with lake_depth > 0
    double area_m2 = 0.0;   // cells * dx^2
    double max_depth_m = 0.0;
};

LakeSummary summarise_lakes(const DepressionFill& fill);

// Appends the field "lake_depth_m" to a snapshot of the same grid, else
// std::invalid_argument. Like the drainage fields (sim/drainage.hpp) it is a
// record, for tools that read snapshots: the lakes follow from the ground and
// the boundary, and world_from_snapshot ignores it.
void add_lake_depth_field(Snapshot& snapshot, const DepressionFill& fill);

namespace detail {

// fill_depressions in its two halves, so that route_flow's flood can run beside
// the second (sim/flow.hpp). The first checks the input and sets sea, base_level and
// sea_level_m; the second sets filled and lake_depth, and reads the other three.
DepressionFill mark_base_level(const Field2D<double>& z, const BoundaryConfig& boundary,
                               double level_m);
void flood_filled(const Field2D<double>& z, DepressionFill& fill);

}  // namespace detail

}  // namespace lm
