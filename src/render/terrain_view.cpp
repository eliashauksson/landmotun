#include "render/terrain_view.hpp"

#include <glad/gl.h>

namespace lm {

TerrainRenderer::TerrainRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "terrain.vert", shader_dir / "terrain.frag") {
    glCreateVertexArrays(1, &vao_);
}

TerrainRenderer::~TerrainRenderer() { glDeleteVertexArrays(1, &vao_); }

void TerrainRenderer::draw(const MapRenderer& map, const OrbitCamera& camera,
                           ViewportPx viewport) const {
    if (map.elevation_texture() == 0) {
        return;
    }
    const MapExtent& extent = map.extent();
    const HeightRange heights{map.min_elevation_m(), map.max_elevation_m()};
    const int stride = mesh_stride(extent.nx, extent.ny);
    const int columns = mesh_vertices(extent.nx, stride);
    const int rows = mesh_vertices(extent.ny, stride);

    const CellIndex cell = anchor_cell(extent, {camera.target.x, camera.target.y});
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const auto mvp = to_float_array(
        view_projection(camera, aspect, extent, heights, anchor_position(extent, cell)));

    const GLuint program = program_.id();
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    glProgramUniformMatrix4fv(program, uniform("u_mvp"), 1, GL_FALSE, mvp.data());
    glProgramUniform2i(program, uniform("u_anchor_cell"), cell.i, cell.j);
    glProgramUniform1f(program, uniform("u_dx"), static_cast<float>(extent.dx));
    glProgramUniform1i(program, uniform("u_stride"), stride);
    const unsigned colour = map.colour_texture();
    glProgramUniform1i(program, uniform("u_has_colour"), colour != 0 ? 1 : 0);

    glViewport(0, 0, viewport.width, viewport.height);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(program);
    glBindVertexArray(vao_);
    glBindTextureUnit(0, map.elevation_texture());
    glBindTextureUnit(1, colour);
    // One triangle strip, west to east, for each band between two mesh rows.
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * columns, rows - 1);
    glBindVertexArray(0);
    glUseProgram(0);
    // The 2D map and ImGui are drawn without it.
    glDisable(GL_DEPTH_TEST);
}

}  // namespace lm
