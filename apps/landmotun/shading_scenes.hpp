// The small known worlds that `landmotun --check-shading` draws in 3D, and the
// cameras that look at them. Each scene is there for some of the rules that
// exist in both C++ and GLSL, and keeps the others quiet (small cells for
// little haze, flat ground for a normal straight up), so that a copy that
// drifts fails a line that names it.
//
// The water (a fill's lake_depth and sea only), areas and receivers are written by hand to put water and rivers
// where they are wanted; the simulation would not give them.
//
// WHAT THE SCENES CATCH, each fault tried on purpose. What "normal, ramp, sun", "drawn level,
// shoreline", "haze" and "sediment tint" are for is said at their functions.
// - "valley floor", the floors and gravel of the finer ground beside a river: the gravel's tile
//   texture read a texel off.
// - "depth, near and far": fixed-point depth, or no clip control.
// - "river paint", "scenic from afar", "scenic lines from afar" and "largest river": any
//   constant, clamp or mix of PAINT changed in the shader alone; the accurate look drawing the
//   line, or a river thinner than a pixel covering more than its share; a search that leaves out
//   the scenic factor or the line; coarse derivatives, since a scenic river's width follows
//   them; and, as their rivers bend and join, a corner left unrounded or the reach of the
//   search's skip halved; the block of NEARBY read a block off.
// - "patches and sliding": a value not mixed between levels, the last cell sliding, a patch in
//   the picture culled.
// - "finer ground", the levels below 0: the parent's slopes taken as the vertex's own, level
//   -1's parent taken from the tile, a tile read a texel off or from a wrong slot, a tile's
//   water depth worked out from its level and ground and not read, a cull range too small. Its
//   last two views, of the free camera low over the ground: a near plane too far away for that
//   (the level one), the pitch left out (the one that looks up).
// - "tiles missing", frames drawn before all tiles are made: a vertex beside a coarser patch,
//   or one that touches it with its corner alone, not forced; level -1's forced parent taken
//   from the tile.
// - The coloured scenes: the whole light on a coloured ground, whole cells in place of the
//   interpolated ones, the tints mixed in, rivers over the drainage area, an edge of hard rock
//   twice or half as wide.
// - "shoreline, low sea" and "finer ground, low sea": the ramp starting at the sea's level of the
//   moment, or at 0; the sea drawn at 0.
// - Every scene once more 60 m lower (check_moved): the same, and the haze's heights counted from
//   0, which no scene sees against the CPU, as it changes no channel by more than one step.
// - "finer ground, filled", the first frame after a filled cache is adopted: a tile copied to
//   another's slot.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/colour_scales.hpp"
#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/map_texels.hpp"
#include "detail/source.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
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
    gravel,        // ground with gravel on it
    coarse,        // ground of a patch above level 0
    sliding,       // a triangle with a corner between two levels
    fine,          // ground of a patch below level 0
    fine_gravel,   // such ground with gravel, where no corner slides: so the tile's own
    fine_sliding,  // a triangle below level 0 with a corner between two levels
    finest,        // ground of the finest level there is
    to_cells,      // a triangle of level -1 with a corner on its way to the cells
    from_cells,    // ground of a patch of level 0, in a view that has finer ground
    held,          // a triangle below level -1 with a corner that slid fully only since a
                   // coarser patch touches it
    held_to_cells,  // the same at level -1
    held_corner,   // either, with a corner that only a patch diagonally beside holds
    fine_water_beyond,  // water of a patch below level 0 where the cells' mesh is dry
    fine_land_beyond,   // the reverse
    on_area,       // ground coloured by the drainage area (these four)
    on_uplift,
    on_sediment,
    on_hardness,
    hard_edge,     // hard rock covers part of the pixel
    sea_cell_land,  // land of a sea cell, natural under the drainage area
    river_on_dark,  // a river over a low value of the sediment
    river_on_light,  // over a high one, and over the uplift
    river_on_rock,  // over the rock's hardness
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
    std::optional<lm::FreeCamera> free;  // in its place, as in flight
    double exaggeration = 1.0;
    lm::ViewportPx viewport{400, 300};
    lm::Look look = lm::Look::accurate;

    lm::EyeView eye() const { return free ? lm::EyeView(*free) : lm::EyeView(camera); }
};

struct Scene {
    const char* name = "";   // the rules it is there for
    lm::Field2D<double> z;   // metres
    lm::Field2D<double> sediment;  // thickness, metres
    lm::Field2D<double> gravel;    // every cell's share of the tint
    lm::DepressionFill fill;
    double colours_from_m = 0.0;  // where the heights' colours start
    lm::Field2D<double> area_m2;
    lm::Field2D<std::uint32_t> receiver;
    lm::Field2D<double> uplift_factor;  // empty if the scene has none
    lm::Field2D<double> k_factor;       // of its rock; empty if that is uniform
    // With this ground and sediment, if the view shows ground finer than the cells.
    std::optional<lm::World> world;
    // With the fill, areas and receivers above, if that ground has channels and floors too.
    std::optional<lm::GroundWater> water;
    bool rivers = false;     // whether rivers are shown
    lm::GroundColour ground = lm::GroundColour::natural;
    SceneTiles tiles = SceneTiles::settled;
    std::vector<SceneView> views;
    std::vector<Branch> needs;
};

// The river threshold of every scene, m^2.
inline constexpr double scene_river_threshold_m2 = 1000.0;
// The discharge of a square metre of drainage area in every scene, m^3/s: 1 from 1 km^2.
inline constexpr double scene_discharge_per_m2 = 1e-6;

// What the finer ground of a scene with a world is made from. Points into the scene.
lm::DetailSource detail_of(const Scene& scene);

// What the renderer gets of the scene's map.
lm::MapTexels texels_of(const Scene& scene);

// The scene this many metres higher: ground, rock, sea, where the colours start, and cameras.
Scene moved_by(Scene scene, double metres);

std::vector<Scene> shading_scenes();

// The map of the 2D check of what is drawn over what: 64 x 64 cells with sea, a lake, rivers
// that run into both, sediment from none to 200 m, hard and soft rock and an uplift map. It has
// no views.
Scene layers_scene();
