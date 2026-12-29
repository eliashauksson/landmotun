#include "render/model_view.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

#include <glad/gl.h>

#include "render/gl_context.hpp"
#include "sim/hillshade.hpp"

namespace lm {
namespace {

// As in the buffer.
struct Vertex {
    std::array<float, 3> at;
    std::array<float, 3> normal;
    std::array<float, 3> colour;
};

std::array<float, 3> floats(double a, double b, double c) {
    return {static_cast<float>(a), static_cast<float>(b), static_cast<float>(c)};
}
std::array<float, 3> floats(vec3 v) { return floats(v.x, v.y, v.z); }

}  // namespace

ModelRenderer::ModelRenderer(const std::filesystem::path& shader_dir, const Model& model)
    : program_(shader_dir / "model.vert", shader_dir / "model.frag"),
      radius_m_(model_radius_m(model)) {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    for (const ModelPart& part : model.parts) {
        const auto first_vertex = static_cast<std::uint32_t>(vertices.size());
        for (const ModelVertex& vertex : part.vertices) {
            const Rgb& colour = vertex.colour;
            vertices.push_back({floats(vertex.at), floats(vertex.normal),
                                floats(colour[0], colour[1], colour[2])});
        }
        parts_.push_back({.turns = part.turns,
                          .first_index = static_cast<int>(indices.size()),
                          .indices = static_cast<int>(3 * part.triangles.size())});
        for (const auto& triangle : part.triangles) {
            for (const std::uint32_t corner : triangle) {
                indices.push_back(first_vertex + corner);
            }
        }
    }
    glCreateBuffers(1, &vertex_buffer_);
    glNamedBufferStorage(vertex_buffer_,
                         static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                         vertices.data(), 0);
    glCreateBuffers(1, &index_buffer_);
    glNamedBufferStorage(index_buffer_,
                         static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                         indices.data(), 0);
    glCreateVertexArrays(1, &vao_);
    glVertexArrayElementBuffer(vao_, index_buffer_);
    static_assert(sizeof(Vertex) == 9 * sizeof(GLfloat));
    glVertexArrayVertexBuffer(vao_, 0, vertex_buffer_, 0, sizeof(Vertex));
    const auto attribute = [this](GLuint location, std::size_t offset) {
        glEnableVertexArrayAttrib(vao_, location);
        glVertexArrayAttribFormat(vao_, location, 3, GL_FLOAT, GL_FALSE,
                                  static_cast<GLuint>(offset));
        glVertexArrayAttribBinding(vao_, location, 0);
    };
    attribute(0, offsetof(Vertex, at));
    attribute(1, offsetof(Vertex, normal));
    attribute(2, offsetof(Vertex, colour));
    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    set_uniform(program_.id(), "u_sun", {sun.east, sun.north, sun.up});
    set_uniform(program_.id(), "u_ambient", terrain_ambient);
    set_haze(program_.id());
}

ModelRenderer::~ModelRenderer() {
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(1, &index_buffer_);
    glDeleteBuffers(1, &vertex_buffer_);
}

void ModelRenderer::draw(const ModelPlace& place, const EyeView& eye, ViewportPx viewport,
                         double exaggeration, double sea_m) const {
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const auto matrix = to_float_array(view_projection(eye, aspect, eye.position));
    const GLuint program = program_.id();
    glProgramUniformMatrix4fv(program, glGetUniformLocation(program, "u_view_projection"), 1,
                              GL_FALSE, matrix.data());
    set_uniform(program, "u_eye_over_sea", eye.position.z - exaggeration * sea_m);
    glViewport(0, 0, viewport.width, viewport.height);
    begin_reversed_depth();
    glUseProgram(program);
    glBindVertexArray(vao_);
    for (const Part& part : parts_) {
        const PartAxes axes = part_axes(part.turns, place);
        // Column by column.
        const std::array columns{floats(axes.x), floats(axes.y), floats(axes.z)};
        glProgramUniformMatrix3fv(program, glGetUniformLocation(program, "u_axes"), 1, GL_FALSE,
                                  columns.front().data());
        const vec3 from_eye = place.at - eye.position + axes.offset;
        set_uniform(program, "u_from_eye", {from_eye.x, from_eye.y, from_eye.z});
        glDrawElements(GL_TRIANGLES, part.indices, GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(static_cast<std::uintptr_t>(
                           static_cast<std::size_t>(part.first_index) * sizeof(std::uint32_t))));
    }
    glBindVertexArray(0);
    glUseProgram(0);
    end_reversed_depth();
}

void ModelRenderer::draw_smooth(SmoothEdges& edges, const ModelPlace& place, const EyeView& eye,
                                ViewportPx viewport, double exaggeration, double sea_m) const {
    edges.draw(viewport, shown_box(eye, viewport, place.at, radius_m_),
               [&] { draw(place, eye, viewport, exaggeration, sea_m); });
}

}  // namespace lm
