// The 3D view: the map's elevation as a surface, seen by an orbit camera, lit by
// the 2D hillshade's sun and coloured by elevation, slope and sediment, with the sea and
// lakes at their water surfaces and, if chosen, rivers, against a sky, with distant ground fading into
// haze. Drawn by shaders/terrain.vert and terrain.frag, and sky.vert and
// sky.frag. `landmotun --check-shading` repeats draw()'s camera set-up (anchor
// and matrix) on the CPU. The mesh (core/view3d.hpp) has no vertex buffer: the vertex
// shader works out each vertex from its number and reads the elevation and water
// textures that MapRenderer uploaded. The rivers come from its drainage area and
// flow textures, its overlay choice and its river threshold.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <filesystem>

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/map_view.hpp"
#include "render/shader.hpp"

namespace lm {

// Must be destroyed while its GL context is still current.
class TerrainRenderer {
public:
    // shader_dir holds the terrain and sky shaders. Throws std::runtime_error.
    explicit TerrainRenderer(const std::filesystem::path& shader_dir);
    ~TerrainRenderer();
    TerrainRenderer(const TerrainRenderer&) = delete;
    TerrainRenderer& operator=(const TerrainRenderer&) = delete;

    // Draws the sky and map's surface over the whole viewport of the current
    // framebuffer, which must have a float depth buffer (SceneTarget or
    // draw_offscreen, render/gl_context.hpp): the depth is reversed (core/math.hpp,
    // NDC), and fixed-point depth would show far ground through near. The sky covers
    // every pixel and the depth is cleared here, so the caller clears nothing.
    // Heights are drawn times exaggeration (> 0), and camera.target.z must be such
    // a drawn height (core/view3d.hpp). Leaves the depth test off and the clip
    // control and depth compare at OpenGL's defaults. Draws nothing before
    // map.upload().
    void draw(const MapRenderer& map, const OrbitCamera& camera, ViewportPx viewport,
              double exaggeration) const;

private:
    ShaderProgram program_;
    ShaderProgram sky_program_;
    unsigned vao_ = 0;  // empty: the vertex shader needs no vertex data
};

}  // namespace lm
