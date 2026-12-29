// `landmotun --check-shading`: draws with the real shaders offscreen and compares
// the pixels with the same picture worked out on the CPU from the C++ copies of
// the shaders' rules. Needs a GPU, so ctest does not run it.
//
// 2D: the loaded map at one pixel per cell against colour.png's pixels, and a small map in every
// ground colour, with and without rivers and water, against the rule of what is drawn over what
// (flat_picture in shading_reference.hpp).
//
// 3D: the scenes of shading_scenes.hpp (the CPU's picture: shading_reference.hpp). For
// each pixel the CPU finds the triangle under its centre (of the patches of
// choose_patches or, while tiles are missing and after a filled cache is adopted, of those
// the renderer drew),
// interpolates what the vertex shader would give its corners
// (patch_vertex, which takes drawn_level, vertex_water_depth and mesh_normal on two
// levels; tile_vertex below level 0) and shades that as terrain.frag does
// (ramp_colour, sun_direction, river_paint, ground_value, value_change, hard_share, scale_colour,
// river_over, haze_amount). The fragment
// shader's own steps that have no C++ copy (the rock, sand and gravel blends, light, the
// exaggerated normal, the river and haze mixes, dFdxFine and dFdyFine) are written again here.
// (With dFdx and dFdy, which Intel Iris Xe takes as coarse, scenic rivers some 60 pixels
// wide were off by up to 8 at their edges.)
//
// The finer ground is seen by the free camera too, as in flight, also with its sea lower; the
// other views are the orbit camera's.
//
// The 3D model of the plane: model_check.hpp.
//
// Not compared: the sky (sky.frag); the smoothing of edges (lm::SceneTarget), which these pictures
// go without;
// the drawing without a water, sediment or gravel texture; the 2D map zoomed out, from its
// coloured copy; and the haze's branch for ground within 2 m of the eye's height, which no
// picture can show to a byte, such ground being near.
#pragma once

#include "core/field2d.hpp"
#include "core/model.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"

// map holds z, and plane is the model that is seen in flight. Prints the differences and returns the exit status: 1 if a
// picture differs by more than its limit, or a 3D scene no longer shows what it
// is there for.
int check_shading(const lm::MapRenderer& map, const lm::Field2D<double>& z,
                  lm::TerrainRenderer& terrain, const lm::Model& plane);
