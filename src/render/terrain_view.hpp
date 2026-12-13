// The 3D view: the map's elevation as a surface, seen by an orbit camera, lit by
// the 2D hillshade's sun and coloured by elevation, slope and sediment, with the sea and
// lakes at their water surfaces and, if chosen, rivers, against a sky, with distant ground fading into
// haze. Drawn by shaders/terrain.vert and terrain.frag, and sky.vert and
// sky.frag. `landmotun --check-shading` repeats draw()'s set-up (anchor, matrix
// and patches) on the CPU. The ground is drawn in patches that get finer towards the
// eye (core/terrain_lod.hpp), chosen anew in each frame. A patch is only its name:
// the vertex shader works out each vertex from that and its number, and reads the
// elevation, water and sediment textures that MapRenderer uploaded. The rivers come
// from its drainage area and flow textures, its overlay choice and its river
// threshold.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <filesystem>

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/map_view.hpp"
#include "render/shader.hpp"

namespace lm {

// The range of heights the 3D view draws, which its patches and camera limits go by.
HeightRange drawn_heights(const MapRenderer& map, double exaggeration);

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
    // map.upload(). Returns the number of patches drawn.
    int draw(const MapRenderer& map, const OrbitCamera& camera, ViewportPx viewport,
             double exaggeration) const;

private:
    ShaderProgram program_;
    ShaderProgram sky_program_;
    unsigned vao_ = 0;
    unsigned index_buffer_ = 0;  // the triangles of one patch
    unsigned patch_buffer_ = 0;  // the PatchIds of the frame
};

}  // namespace lm
