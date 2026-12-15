// The small known worlds that `landmotun --check-shading` draws in 3D, and the
// cameras that look at them. Each scene is there for some of the rules that
// exist in both C++ and GLSL, and keeps the others quiet (small cells for
// little haze, flat ground for a normal straight up), so that a copy that
// drifts fails a line that names it.
//
// The water (a fill's lake_depth and sea only), areas and receivers are written by hand to put water and rivers
// where they are wanted; the simulation would not give them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "sim/depressions.hpp"
#include "sim/world.hpp"

// What a pixel of a scene can show. The check counts them and fails a scene
// that no longer reaches one it needs.
enum class Branch : std::size_t {
    land,          // dry ground
    water,         // sea or lake
    rock,          // ground steep enough to show some bare rock
    unlit,         // ground facing away from the sun
    river,         // a river covers some of the pixel
    river_capped,  // such a pixel, with more cells per pixel than the cap
    river_line,       // such a pixel, of a river as wide as RiverWidthRule says (these four)
    river_law,
    river_widened,
    river_width_cap,
    last_band,     // the mesh's easternmost step
    sand,          // ground with the full sediment tint
    part_sand,     // ground with part of it
    coarse,        // ground of a patch above level 0
    sliding,       // a triangle with a corner between two levels
    fine,          // ground of a patch below level 0
    fine_sliding,  // such a triangle, with a corner between two levels
    finest,        // ground of the finest level there is
    to_cells,      // a triangle of level -1 with a corner on its way to the cells
    from_cells,    // ground of a patch of level 0, in a view that has finer ground
    held,          // a triangle below level -1 with a corner that slid fully only since a
                   // coarser patch touches it
    held_to_cells,  // the same at level -1
    held_corner,   // either, with a corner that only a patch diagonally beside holds
    fine_water_beyond,  // water of a patch below level 0 where the cells' mesh is dry
    fine_land_beyond,   // the reverse
    count
};

// How the tiles of a scene's finer ground come to be there.
enum class SceneTiles {
    settled,  // made by the frames; compared once none is missing
    missing,  // the same, compared before that
    filled,   // made ahead for the view and adopted, as for a picture of a run; the first
              // frame is compared
};

struct SceneView {
    lm::OrbitCamera camera;  // target.z is a drawn height
    double exaggeration = 1.0;
    lm::ViewportPx viewport{400, 300};
    lm::Look look = lm::Look::accurate;
};

struct Scene {
    const char* name = "";   // the rules it is there for
    lm::Field2D<double> z;   // metres
    lm::Field2D<double> sediment;  // thickness, metres
    lm::DepressionFill fill;
    lm::Field2D<double> area_m2;
    lm::Field2D<std::uint32_t> receiver;
    // With this ground and sediment, if the view shows ground finer than the cells.
    std::optional<lm::World> world;
    bool rivers = false;     // whether the river overlay is on
    SceneTiles tiles = SceneTiles::settled;
    std::vector<SceneView> views;
    std::vector<Branch> needs;
};

// The river threshold of every scene, m^2.
inline constexpr double scene_river_threshold_m2 = 1000.0;
// The discharge of a square metre of drainage area in every scene, m^3/s: 1 from 1 km^2.
inline constexpr double scene_discharge_per_m2 = 1e-6;

std::vector<Scene> shading_scenes();
