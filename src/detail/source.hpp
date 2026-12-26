#pragma once

// What the ground finer than a cell is made from: the fields of one map, and the part of them
// around a box of cells with the base surface on it. The names are those of detail/ground.hpp,
// which has the rules. The functions are in ground.cpp, beside the surface that calls them for
// every point.

#include <cstddef>
#include <cstdint>

#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "detail/flow_base.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/geology.hpp"
#include "sim/world.hpp"

namespace lm {

// What the detail of one map is made from. Views: nothing is copied, and what they
// point to must outlive it. World state that detail comes to depend on belongs here.
struct DetailSource {
    const Field2D<double>* ground = nullptr;      // bedrock + sediment, metres
    const Field2D<double>* lake_depth = nullptr;  // DepressionFill's
    const Field2D<std::uint8_t>* sea = nullptr;   // and its sea
    double sea_level_m = 0.0;                     // and the level that this stands at
    const Field2D<double>* sediment = nullptr;
    const Field2D<double>* bedrock = nullptr;
    const Geology* geology = nullptr;
    std::uint64_t seed = 0;
    // CHANNELS. None of them: no rivers.
    const Field2D<std::uint32_t>* receiver = nullptr;  // FlowRouting's
    const Field2D<double>* area_m2 = nullptr;          // Drainage's
    double discharge_per_m2 = 0.0;                     // m^3/s per m^2 of drainage area
    const Field2D<double>* floor_width_m = nullptr;    // World's; none in a world without
};

// ground must be world.elevation() and fill its fill. Throws std::invalid_argument if
// the grids differ. The rest of the world was checked when it was made, stepped or
// loaded: this is asked for in every frame, so it looks at no cell.
DetailSource detail_source(const World& world, const Field2D<double>& ground,
                           const DepressionFill& fill);
// The same with rivers, and the floors of their valleys if the world has them. water must be
// ground_water of this ground and the world's rain.
DetailSource detail_source(const World& world, const Field2D<double>& ground,
                           const GroundWater& water);

// What the surface reads of cell k of the map: z, its drawn water value (core/view3d.hpp),
// 0 on a dry cell, its drawn level, and z'.
struct SourceCell {
    double ground_m;
    double water;
    double level_m;
    double second_m;
};
SourceCell source_cell(const DetailSource& source, std::size_t k);

// The cell with index k of the map.
inline CellIndex cell_of(const DetailSource& source, std::size_t k) {
    const std::size_t nx = static_cast<std::size_t>(source.ground->nx());
    return {static_cast<int>(k % nx), static_cast<int>(k / nx)};
}

// The part of the map that a box of cells needs, as fields for the functions of
// core/view3d.hpp, and the base on it. Those functions hold a neighbour at the field's edge, and
// the links that round a point start up to two cells from the one it is nearest to and end up to
// three from it, so the fields reach `margin` cells further than what is asked of them, except
// at the map's own edges. DetailGround asks for the cells its points are nearest to, and the
// margin also holds the corners of the points' squares and the cells around those.
struct SourceWindow {
    static constexpr int margin = 3;

    double sea_level_m = 0.0;  // the source's
    CellIndex grid_last;       // of the whole map
    CellIndex first;           // of the fields
    Field2D<double> ground;
    Field2D<double> water;    // the drawn water values, 0 on a dry cell
    Field2D<double> second;   // z'
    bool deep_shore = false;  // whether they hold both a dry cell and one with z' != z
    FlowLinks links;

    SourceWindow() = default;
    // For the points nearest to the cells from `from` to `to`, both included.
    SourceWindow(const DetailSource& source, CellIndex from, CellIndex to);

    // The highest drawn level of the wet cells in the 3 x 3 around cell (i, j) of the
    // fields, or -infinity.
    double highest_water_around(int i, int j) const;
    // F and the base of one of the two height fields.
    double flow_facets(const Field2D<double>& heights, double u, double v) const;
    double base(const Field2D<double>& heights, double u, double v) const;
    double land_weight(double u, double v) const;    // w
    double smooth_ground(double u, double v) const;  // G
};

}  // namespace lm
