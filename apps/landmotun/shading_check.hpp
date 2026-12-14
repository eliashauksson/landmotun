// `landmotun --check-shading`: draws with the real shaders offscreen and compares
// the pixels with the same picture worked out on the CPU from the C++ copies of
// the shaders' rules. Needs a GPU, so ctest does not run it.
//
// 2D: the loaded map at one pixel per cell against colour.png's pixels.
//
// 3D: the scenes of shading_scenes.hpp (the CPU's picture: shading_reference.hpp). For
// each pixel the CPU finds the triangle under its centre (of the patches of
// choose_patches or, while tiles are missing and after a filled cache is adopted, of those
// the renderer drew),
// interpolates what the vertex shader would give its corners
// (patch_vertex, which takes drawn_level, vertex_water_depth and mesh_normal on two
// levels; tile_vertex below level 0) and shades that as terrain.frag does
// (ramp_colour, sun_direction, river_coverage, haze_amount). The fragment
// shader's own steps that have no C++ copy (rock blend, light, the exaggerated
// normal, the river and haze mixes, dFdx and dFdy) are written again here. The
// derivatives are taken as fine ones, along the pixel's own row and column.
// (With dFdxFine or dFdxCoarse forced in the shader, the river scene stayed
// within the limit on Intel Iris Xe.)
//
// Not compared: the sky (sky.frag); the drawing without a water texture; and
// the haze's branch for ground within 2 m of the eye's height, which no picture
// can show to a byte, such ground being near.
#pragma once

#include "core/field2d.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"

// map holds z. Prints the differences and returns the exit status: 1 if a
// picture differs by more than its limit, or a 3D scene no longer shows what it
// is there for.
int check_shading(const lm::MapRenderer& map, const lm::Field2D<double>& z,
                  lm::TerrainRenderer& terrain);
