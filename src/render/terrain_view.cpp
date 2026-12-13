#include "render/terrain_view.hpp"

#include <cmath>
#include <numbers>

#include <glad/gl.h>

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
// RIVERS in core/view3d.hpp).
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
}

}  // namespace

TerrainRenderer::TerrainRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "terrain.vert", shader_dir / "terrain.frag"),
      sky_program_(shader_dir / "sky.vert", shader_dir / "sky.frag") {
    glCreateVertexArrays(1, &vao_);
    set_look(program_.id());  // a program keeps its uniforms
}

TerrainRenderer::~TerrainRenderer() { glDeleteVertexArrays(1, &vao_); }

void TerrainRenderer::draw(const MapRenderer& map, const OrbitCamera& camera,
                           ViewportPx viewport, double exaggeration) const {
    if (map.elevation_texture() == 0) {
        return;
    }
    const MapExtent& extent = map.extent();
    const int stride = mesh_stride(extent.nx, extent.ny);
    const int columns = mesh_vertices(extent.nx, stride);
    const int rows = mesh_vertices(extent.ny, stride);

    const CellIndex cell = anchor_cell(extent, {camera.target.x, camera.target.y});
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const vec3 anchor = anchor_position(extent, cell);
    const auto mvp = to_float_array(view_projection(camera, aspect, anchor));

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
    glProgramUniform1i(program, uniform("u_stride"), stride);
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
    // One triangle strip, west to east, for each band between two mesh rows.
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * columns, rows - 1);
    glBindVertexArray(0);
    glUseProgram(0);
    // The 2D map and ImGui are drawn after this, without depth and with OpenGL's
    // own clip space.
    glDisable(GL_DEPTH_TEST);
    glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
    glDepthFunc(GL_LESS);
}

}  // namespace lm
