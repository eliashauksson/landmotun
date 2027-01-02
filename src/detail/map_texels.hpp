#pragma once

// What the graphics card gets of a map: the arrays that become the textures of
// MapRenderer (render/map_view.hpp, which says what each is for). No GL, so that the
// simulation's worker makes them (session/sim_thread.hpp) and the thread that draws only
// has to send them.

#include <cstdint>
#include <vector>

#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "sim/depressions.hpp"

namespace lm {

// Texel (i, j) = cell (i, j), rows from the south; for display only, nothing reads them back
// into the simulation.
struct MapTexels {
    MapExtent extent;
    HeightRange heights;       // of the ground, from the doubles, as in colour_pixels()
    double area_max_m2 = 0.0;  // the largest drainage area
    double discharge_per_m2 = 0.0;
    double sea_level_m = 0.0;     // fill's
    double colours_from_m = 0.0;  // the height that the heights' colours start at
    std::vector<float> elevation;
    std::vector<float> water;  // drawn_water (core/view3d.hpp)
    std::vector<float> area;   // m^2
    Field2D<std::uint8_t> links;  // river_link_byte (core/river_lines.hpp)
    Field2D<float> nearby;        // a texel a block of cells: NEARBY, the same file
    std::vector<float> uplift;    // empty: the world has none, or same_uplift
    std::vector<float> sediment;  // metres
    std::vector<float> hardness;  // 1 on hard rock, else 0; empty on uniform rock
    std::vector<std::uint8_t> gravel;  // the share of the gravel tint, in 255ths
    // The uplift map is that of the map now drawn, which the renderer then goes on using. No
    // step changes it, so it need not be sent with every picture of a run.
    bool same_uplift = false;
};

// Made from z (metres), the water of fill and the drainage area (m^2), with receiver
// FlowRouting::receiver of that fill, all on the same grid.
// uplift_factor is the world's map, on the same grid, or empty. sediment is the thickness in
// metres, on the same grid. k_factor is rock_k_factor of the world (sim/geology.hpp), on the
// same grid, or empty for uniform rock.
// discharge_per_m2 is the discharge of a square metre of drainage area at the world's rain
// (DISCHARGE in sim/drainage.hpp), m^3/s. gravel is every cell's share of the gravel tint, 0
// to 1 (cell_gravels, detail/channels.hpp), on the same grid, or empty for none.
// colours_from_m is the height that the heights' colours start at, in 3D and where 2D shows
// water: lowest_sea_level of the world (core/sea_level.hpp), so that a place keeps its colour
// while the sea moves.
// Throws std::invalid_argument for an empty field, grids of different sizes, a value that is not
// finite as a float, a discharge that is not finite or negative, colours that start at no finite
// height, or a receiver that is not the cell or a neighbour.
MapTexels map_texels(const Field2D<double>& z, const DepressionFill& fill,
                     const Field2D<double>& drainage_area_m2,
                     const Field2D<std::uint32_t>& receiver,
                     const Field2D<double>& uplift_factor, const Field2D<double>& sediment,
                     const Field2D<double>& k_factor, double discharge_per_m2,
                     const Field2D<double>& gravel, double colours_from_m);

}  // namespace lm
