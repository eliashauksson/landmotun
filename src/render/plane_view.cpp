#include "render/plane_view.hpp"

#include <cstddef>
#include <vector>

#include <glad/gl.h>

#include "core/plane_shape.hpp"
#include "render/gl_context.hpp"
#include "sim/hillshade.hpp"

namespace lm {

PlaneRenderer::PlaneRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "plane.vert", shader_dir / "plane.frag") {
    glCreateBuffers(1, &vertex_buffer_);
    glCreateVertexArrays(1, &vao_);
    static_assert(sizeof(PlaneVertex) == 6 * sizeof(GLfloat));
    glVertexArrayVertexBuffer(vao_, 0, vertex_buffer_, 0, sizeof(PlaneVertex));
    const auto attribute = [this](GLuint location, std::size_t offset) {
        glEnableVertexArrayAttrib(vao_, location);
        glVertexArrayAttribFormat(vao_, location, 3, GL_FLOAT, GL_FALSE,
                                  static_cast<GLuint>(offset));
        glVertexArrayAttribBinding(vao_, location, 0);
    };
    attribute(0, offsetof(PlaneVertex, from_eye));
    attribute(1, offsetof(PlaneVertex, colour));
}

PlaneRenderer::~PlaneRenderer() {
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(1, &vertex_buffer_);
}

void PlaneRenderer::draw(const Flight& flight, const EyeView& eye, ViewportPx viewport,
                         double exaggeration, double sea_m) {
    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    const std::vector<PlaneVertex> vertices =
        plane_vertices(flight, exaggeration, eye, {sun.east, sun.north, sun.up}, sea_m);
    // New storage in every frame, so that this does not wait for the last one.
    glNamedBufferData(vertex_buffer_,
                      static_cast<GLsizeiptr>(vertices.size() * sizeof(PlaneVertex)),
                      vertices.data(), GL_STREAM_DRAW);
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const auto matrix = to_float_array(view_projection(eye, aspect, eye.position));
    const GLuint program = program_.id();
    glProgramUniformMatrix4fv(program, glGetUniformLocation(program, "u_view_projection"), 1,
                              GL_FALSE, matrix.data());
    glViewport(0, 0, viewport.width, viewport.height);
    begin_reversed_depth();
    glUseProgram(program);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glBindVertexArray(0);
    glUseProgram(0);
    end_reversed_depth();
}

}  // namespace lm
