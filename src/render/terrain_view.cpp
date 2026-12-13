#include "render/terrain_view.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

#include <glad/gl.h>

#include "core/terrain_lod.hpp"
#include "sim/hillshade.hpp"

namespace lm {
namespace {

// The sky overhead; at the horizon it is sky_horizon_colour.
constexpr float zenith_colour[3] = {0.33f, 0.52f, 0.78f};

void set_vec3(GLuint program, const char* name, vec3 v) {
    glProgramUniform3f(program, glGetUniformLocation(program, name), static_cast<float>(v.x),
                       static_cast<float>(v.y), static_cast<float>(v.z));
}

vec3 colour(const std::array<double, 3>& rgb) { return {rgb[0], rgb[1], rgb[2]}; }

// The terrain shader's constants that are the same in every picture (LOOK and
// RIVERS in core/view3d.hpp, SLIDING in core/terrain_lod.hpp).
void set_look(GLuint program) {
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    const auto set = [&](const char* name, double v) {
        glProgramUniform1f(program, uniform(name), static_cast<float>(v));
    };
    set("u_ambient", terrain_ambient);
    set_vec3(program, "u_water_colour", colour(terrain_water_colour));
    set("u_rock_starts_cos", rock_starts_cos);
    set("u_all_rock_cos", all_rock_cos);
    set_vec3(program, "u_sand_colour", colour(sand_colour));
    set("u_sand_full", sand_full_m);
    glProgramUniform1ui(program, uniform("u_river_source_bit"), river_source_bit);
    glProgramUniform1ui(program, uniform("u_river_direction_mask"), river_direction_mask);
    set("u_river_half_width_cells", river_half_width_cells);
    set("u_river_min_half_width_px", river_min_half_width_px);
    set("u_river_max_cells_per_pixel", river_max_cells_per_pixel);
    glProgramUniform1i(program, uniform("u_patch_quads"), patch_quads);
    set("u_slide_start", slide_start);
    set("u_slide_end", slide_end);
}

constexpr int patch_indices = 6 * patch_quads * patch_quads;
static_assert((patch_quads + 1) * (patch_quads + 1) <=
                  std::numeric_limits<std::uint16_t>::max() + 1,
              "a patch's vertices are numbered in 16 bits");

// The triangles of one patch, its vertices numbered row by row from the south-west.
// Each quad is cut along its north-west to south-east diagonal.
std::vector<std::uint16_t> patch_triangles() {
    std::vector<std::uint16_t> indices;
    indices.reserve(patch_indices);
    for (int row = 0; row < patch_quads; ++row) {
        for (int column = 0; column < patch_quads; ++column) {
            const int south_west = row * (patch_quads + 1) + column;
            const int north_west = south_west + patch_quads + 1;
            for (const int vertex : {south_west, north_west, south_west + 1, north_west,
                                     south_west + 1, north_west + 1}) {
                indices.push_back(static_cast<std::uint16_t>(vertex));
            }
        }
    }
    return indices;
}

}  // namespace

TerrainRenderer::TerrainRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "terrain.vert", shader_dir / "terrain.frag"),
      sky_program_(shader_dir / "sky.vert", shader_dir / "sky.frag") {
    const std::vector<std::uint16_t> indices = patch_triangles();
    glCreateBuffers(1, &index_buffer_);
    glNamedBufferStorage(index_buffer_,
                         static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint16_t)),
                         indices.data(), 0);
    glCreateBuffers(1, &patch_buffer_);
    glCreateVertexArrays(1, &vao_);
    glVertexArrayElementBuffer(vao_, index_buffer_);
    // a_patch: one PatchId an instance.
    static_assert(sizeof(PatchId) == 3 * sizeof(GLint) && offsetof(PatchId, level) == 0 &&
                  offsetof(PatchId, x) == sizeof(GLint));
    glVertexArrayVertexBuffer(vao_, 0, patch_buffer_, 0, sizeof(PatchId));
    glVertexArrayBindingDivisor(vao_, 0, 1);
    glEnableVertexArrayAttrib(vao_, 0);
    glVertexArrayAttribIFormat(vao_, 0, 3, GL_INT, 0);
    set_look(program_.id());  // a program keeps its uniforms
}

TerrainRenderer::~TerrainRenderer() {
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(1, &patch_buffer_);
    glDeleteBuffers(1, &index_buffer_);
}

HeightRange drawn_heights(const MapRenderer& map, double exaggeration) {
    return shown_heights({map.min_elevation_m(), map.max_elevation_m()}, exaggeration);
}

int TerrainRenderer::draw(const MapRenderer& map, const OrbitCamera& camera,
                          ViewportPx viewport, double exaggeration) const {
    if (map.elevation_texture() == 0) {
        return 0;
    }
    const MapExtent& extent = map.extent();
    const CellIndex cell = anchor_cell(extent, {camera.target.x, camera.target.y});
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const vec3 anchor = anchor_position(extent, cell);
    const mat4 matrix = view_projection(camera, aspect, anchor);
    const auto mvp = to_float_array(matrix);

    const HeightRange heights = drawn_heights(map, exaggeration);
    const LodView lod = lod_view(camera, extent, heights, viewport);
    std::vector<PatchId> patches = choose_patches(lod, extent);
    std::erase_if(patches, [&](PatchId patch) {
        return !patch_in_view(patch, extent, heights, matrix, anchor);
    });
    // New storage in every frame, so that this does not wait for the last one.
    glNamedBufferData(patch_buffer_, static_cast<GLsizeiptr>(patches.size() * sizeof(PatchId)),
                      patches.data(), GL_STREAM_DRAW);

    const GLuint sky = sky_program_.id();
    const CameraBasis basis = camera_basis(camera);
    const double half_height = std::tan(orbit_fovy_deg * std::numbers::pi / 360.0);
    set_vec3(sky, "u_forward", basis.forward);
    set_vec3(sky, "u_right", basis.right * (half_height * aspect));
    set_vec3(sky, "u_up", basis.up * half_height);
    set_vec3(sky, "u_horizon_colour", colour(sky_horizon_colour));
    glProgramUniform3fv(sky, glGetUniformLocation(sky, "u_zenith_colour"), 1, zenith_colour);

    const GLuint program = program_.id();
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    glProgramUniformMatrix4fv(program, uniform("u_mvp"), 1, GL_FALSE, mvp.data());
    glProgramUniform2i(program, uniform("u_anchor_cell"), cell.i, cell.j);
    glProgramUniform1f(program, uniform("u_dx"), static_cast<float>(extent.dx));
    glProgramUniform1i(program, uniform("u_top_level"), lod.top_level);
    glProgramUniform2f(program, uniform("u_lod_eye"), static_cast<float>(lod.eye.x - anchor.x),
                       static_cast<float>(lod.eye.y - anchor.y));
    glProgramUniform1f(program, uniform("u_lod_height"), static_cast<float>(lod.height_m));
    glProgramUniform1f(program, uniform("u_lod_range0"), static_cast<float>(lod.range0_m));
    glProgramUniform1f(program, uniform("u_sea_level"), static_cast<float>(sea_level_m));
    glProgramUniform1f(program, uniform("u_exaggeration"), static_cast<float>(exaggeration));
    const double land_height = map.max_elevation_m() - sea_level_m;
    glProgramUniform1f(program, uniform("u_inverse_land_height"),
                       land_height > 0.0 ? static_cast<float>(1.0 / land_height) : 0.0f);
    glProgramUniform1i(program, uniform("u_has_water"), map.water_texture() != 0 ? 1 : 0);
    glProgramUniform1i(program, uniform("u_has_sediment"), map.sediment_texture() != 0 ? 1 : 0);
    // Rivers only: the log of the drainage area is drawn in 2D alone.
    // The flow texture is made only with the area texture.
    const bool rivers = map.overlay() == Overlay::rivers && map.flow_texture() != 0;
    glProgramUniform1i(program, uniform("u_show_rivers"), rivers ? 1 : 0);
    glProgramUniform1f(program, uniform("u_river_threshold"),
                       static_cast<float>(map.river_threshold_m2()));
    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    glProgramUniform3f(program, uniform("u_sun"), static_cast<float>(sun.east),
                       static_cast<float>(sun.north), static_cast<float>(sun.up));

    // Relative to the anchor, as the vertices are.
    set_vec3(program, "u_eye", eye_position(camera) - anchor);
    glProgramUniform1f(program, uniform("u_haze_distance"), static_cast<float>(haze_distance_m));
    glProgramUniform1f(program, uniform("u_haze_scale_height"),
                       static_cast<float>(haze_scale_height_m));
    set_vec3(program, "u_haze_colour", colour(sky_horizon_colour));

    glViewport(0, 0, viewport.width, viewport.height);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao_);
    // The sky first, over every pixel and without depth.
    glDisable(GL_DEPTH_TEST);
    glUseProgram(sky);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Reversed depth (core/math.hpp, NDC). The clear needs the depth mask on.
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    const float infinitely_far = 0.0f;
    glClearBufferfv(GL_DEPTH, 0, &infinitely_far);
    glDepthFunc(GL_GREATER);
    glUseProgram(program);
    glBindTextureUnit(0, map.elevation_texture());
    glBindTextureUnit(1, map.water_texture());  // 0 unbinds
    glBindTextureUnit(2, map.area_texture());
    glBindTextureUnit(3, map.flow_texture());
    glBindTextureUnit(4, map.sediment_texture());
    glDrawElementsInstanced(GL_TRIANGLES, patch_indices, GL_UNSIGNED_SHORT, nullptr,
                            static_cast<GLsizei>(patches.size()));
    glBindVertexArray(0);
    glUseProgram(0);
    // The 2D map and ImGui are drawn after this, without depth and with OpenGL's
    // own clip space.
    glDisable(GL_DEPTH_TEST);
    glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
    glDepthFunc(GL_LESS);
    return static_cast<int>(patches.size());
}

}  // namespace lm
