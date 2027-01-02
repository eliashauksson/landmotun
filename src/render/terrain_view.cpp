#include "render/terrain_view.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

#include <glad/gl.h>

#include "core/river_shape.hpp"
#include "core/terrain_lod.hpp"
#include "core/timer.hpp"
#include "render/gl_context.hpp"
#include "sim/hillshade.hpp"

namespace lm {
namespace {

constexpr int tiles_across = 64;
static_assert(tiles_across * tiles_across == detail_cache_tiles);
constexpr int tile_side = patch_quads + 1;  // vertices
// Of the tile textures A, B and C.
constexpr std::array<GLenum, 3> tile_formats = {GL_RGBA32F, GL_RGBA32F, GL_R8};
constexpr GLsizei tile_texture_count = static_cast<GLsizei>(tile_formats.size());

// The sky overhead; at the horizon it is sky_horizon_colour.
constexpr float zenith_colour[3] = {0.33f, 0.52f, 0.78f};

void set_vec3(GLuint program, const char* name, vec3 v) {
    glProgramUniform3f(program, glGetUniformLocation(program, name), static_cast<float>(v.x),
                       static_cast<float>(v.y), static_cast<float>(v.z));
}

// The terrain shader's constants that are the same in every picture (LOOK in
// core/view3d.hpp, RIVERS in core/river_lines.hpp, SLIDING in core/terrain_lod.hpp).
void set_look(GLuint program) {
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    set_uniform(program, "u_ambient", terrain_ambient);
    set_uniform(program, "u_water_colour", terrain_water_colour);
    set_uniform(program, "u_rock_starts_cos", rock_starts_cos);
    set_uniform(program, "u_all_rock_cos", all_rock_cos);
    set_uniform(program, "u_sand_colour", sand_colour);
    set_uniform(program, "u_sand_full", sand_full_m);
    set_uniform(program, "u_gravel_colour", gravel_colour);
    glProgramUniform1ui(program, uniform("u_river_source_bit"), river_source_bit);
    glProgramUniform1ui(program, uniform("u_river_direction_mask"), river_direction_mask);
    glProgramUniform1i(program, uniform("u_river_line_parts"), river_line_parts);
    glProgramUniform1i(program, uniform("u_river_block_cells"), river_block_cells);
    set_uniform(program, "u_river_width_coefficient", river_width_coefficient_m);
    set_uniform(program, "u_river_width_exponent", river_width_exponent);
    set_uniform(program, "u_river_small_discharge", river_small_discharge_m3_s);
    set_uniform(program, "u_river_inverse_log_span",
                1.0 / std::log(river_large_discharge_m3_s / river_small_discharge_m3_s));
    set_uniform(program, "u_river_true_width_pixel", river_true_width_pixel_m);
    set_uniform(program, "u_river_small_line_px", river_small_line_px);
    set_uniform(program, "u_river_large_line_px", river_large_line_px);
    set_uniform(program, "u_river_max_cells_per_pixel", river_max_cells_per_pixel);
    set_uniform(program, "u_river_max_half_width_cells", river_max_half_width_cells);
    set_uniform(program, "u_river_small_colour", river_small_colour);
    set_uniform(program, "u_river_large_colour", river_large_colour);
    glProgramUniform1i(program, uniform("u_patch_quads"), patch_quads);
    set_uniform(program, "u_slide_start", slide_start);
    set_uniform(program, "u_slide_end", slide_end);
    glProgramUniform1i(program, uniform("u_tiles_across"), tiles_across);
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

TerrainRenderer::TerrainRenderer(const std::filesystem::path& shader_dir, int tiles_per_frame)
    : program_(shader_dir / "terrain.vert", shader_dir / "terrain.frag"),
      sky_program_(shader_dir / "sky.vert", shader_dir / "sky.frag"),
      tiles_(detail_cache_tiles, tiles_per_frame) {
    const std::vector<std::uint16_t> indices = patch_triangles();
    glCreateBuffers(1, &index_buffer_);
    glNamedBufferStorage(index_buffer_,
                         static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint16_t)),
                         indices.data(), 0);
    glCreateBuffers(1, &patch_buffer_);
    glCreateVertexArrays(1, &vao_);
    glVertexArrayElementBuffer(vao_, index_buffer_);
    // One patch an instance: a_patch, its name and its slot, and a_coarser.
    using Instance = DetailFrame::Drawn;
    static_assert(sizeof(Instance) == 5 * sizeof(GLint) && offsetof(Instance, patch) == 0 &&
                  offsetof(PatchId, level) == 0 && offsetof(PatchId, x) == sizeof(GLint) &&
                  offsetof(Instance, slot) == 3 * sizeof(GLint) &&
                  offsetof(Instance, coarser) == 4 * sizeof(GLint));
    glVertexArrayVertexBuffer(vao_, 0, patch_buffer_, 0, sizeof(Instance));
    glVertexArrayBindingDivisor(vao_, 0, 1);
    glEnableVertexArrayAttrib(vao_, 0);
    glVertexArrayAttribIFormat(vao_, 0, 4, GL_INT, 0);
    glEnableVertexArrayAttrib(vao_, 1);
    glVertexArrayAttribIFormat(vao_, 1, 1, GL_INT, offsetof(Instance, coarser));
    glVertexArrayAttribBinding(vao_, 1, 0);  // the same buffer
    set_look(program_.id());
    set_colour_scales(program_.id());
    set_haze(program_.id());
}

TerrainRenderer::~TerrainRenderer() {
    glDeleteTextures(tile_texture_count, tile_textures_.data());  // zeros are ignored
    glDeleteTextures(tile_texture_count, next_textures_.data());
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(1, &patch_buffer_);
    glDeleteBuffers(1, &index_buffer_);
}

bool TerrainRenderer::room_for_tiles(const MapRenderer& map) {
    return map.water_texture() != 0 && map.sediment_texture() != 0 &&
           map.gravel_texture() != 0 && make_tile_textures(tile_textures_, no_room_for_tiles_);
}

bool TerrainRenderer::make_tile_textures(TileTextures& textures, bool& no_room) {
    if (textures[0] != 0 || no_room) {
        return textures[0] != 0;
    }
    clear_gl_errors();
    static_assert(tile_formats.size() == std::tuple_size_v<TileTextures>);
    glCreateTextures(GL_TEXTURE_2D, tile_texture_count, textures.data());
    for (std::size_t k = 0; k < tile_formats.size(); ++k) {
        glTextureStorage2D(textures[k], 1, tile_formats[k], tiles_across * tile_side,
                           tiles_across * tile_side);
        // Without mipmaps a texture needs both filters set (map_view.cpp).
        glTextureParameteri(textures[k], GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(textures[k], GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(tile_texture_count, textures.data());
        textures = {};
        clear_gl_errors();
        no_room = true;
    }
    return !no_room;
}

void TerrainRenderer::upload_tile(const TileTextures& textures, int slot, const Tile& tile) {
    using Texel = std::array<float, 4>;
    const auto texel = [](double r, double g, double b, double a) {
        return Texel{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b),
                     static_cast<float>(a)};
    };
    std::vector<Texel> a;
    std::vector<Texel> b;
    std::vector<float> c;
    a.reserve(tile.vertices.size());
    b.reserve(tile.vertices.size());
    c.reserve(tile.vertices.size());
    for (const TileVertex& vertex : tile.vertices) {
        const TileValues& own = vertex.own;
        a.push_back(texel(own.ground_m, own.level_m, own.water_depth_m, own.sand));
        b.push_back(texel(own.slope_x, own.slope_y, vertex.next.slope_x, vertex.next.slope_y));
        c.push_back(static_cast<float>(own.gravel));
    }
    const auto copy = [slot](GLuint texture, GLenum format, const void* texels_of_tile) {
        glTextureSubImage2D(texture, 0, slot % tiles_across * tile_side,
                            slot / tiles_across * tile_side, tile_side, tile_side, format,
                            GL_FLOAT, texels_of_tile);
    };
    copy(textures[0], GL_RGBA, a.data());
    copy(textures[1], GL_RGBA, b.data());
    copy(textures[2], GL_RED, c.data());
}

void TerrainRenderer::begin(std::vector<DetailFrame::Made>&& tiles) {
    next_tiles_ = std::move(tiles);
    next_sent_ = 0;
}

bool TerrainRenderer::send(std::size_t most_tiles) {
    if (!make_tile_textures(next_textures_, no_room_for_next_)) {
        return true;
    }
    const std::size_t left = next_tiles_.size() - next_sent_;
    const std::size_t end = next_sent_ + std::min(std::max<std::size_t>(most_tiles, 1), left);
    for (; next_sent_ < end; ++next_sent_) {
        DetailFrame::Made& made = next_tiles_[next_sent_];
        upload_tile(next_textures_, made.slot, made.tile);
        made.tile = Tile();  // its memory is not needed any more
    }
    return next_sent_ == next_tiles_.size();
}

void TerrainRenderer::adopt(const MapRenderer& map, TileCache&& filled) {
    next_tiles_.clear();
    next_sent_ = 0;
    if (next_textures_[0] == 0 || !room_for_tiles(map)) {
        return;
    }
    std::swap(tile_textures_, next_textures_);
    tiles_.adopt(std::move(filled));
    tiles_of_ = map.generation();
}

HeightRange drawn_heights(const MapRenderer& map, double exaggeration) {
    return shown_heights({map.min_elevation_m(), map.max_elevation_m()}, exaggeration,
                         map.sea_level_m());
}

DrawStats TerrainRenderer::draw(const MapRenderer& map, const EyeView& eye,
                                ViewportPx viewport, double exaggeration,
                                const DetailSource* detail, Look look, const EyeView* ahead) {
    if (map.elevation_texture() == 0) {
        drawn_.clear();
        return {};
    }
    if (map.generation() != tiles_of_) {
        tiles_.clear();
        tiles_of_ = map.generation();
    }
    const bool no_room_on_gpu = detail != nullptr && !room_for_tiles(map);
    if (no_room_on_gpu) {
        detail = nullptr;
    }
    const MapExtent& extent = map.extent();
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const auto view_from = [&](const EyeView& from) {
        return detail_view(from, viewport, exaggeration, extent,
                           {map.min_elevation_m(), map.max_elevation_m()}, map.sea_level_m());
    };
    const DetailView view = view_from(eye);
    const vec3 anchor = view.anchor;
    const LodView& lod = view.lod;
    const auto mvp = to_float_array(view.view_projection);

    const auto tiles_start = std::chrono::steady_clock::now();
    const std::optional<DetailView> view_ahead =
        ahead != nullptr ? std::optional(view_from(*ahead)) : std::nullopt;
    DetailFrame frame = tiles_.frame(detail, view, view_ahead ? &*view_ahead : nullptr);
    for (const auto& [slot, tile] : frame.made) {
        upload_tile(tile_textures_, slot, tile);
    }
    const double tiles_ms = 1000.0 * seconds_since(tiles_start);
    drawn_ = std::move(frame.patches);
    // New storage in every frame, so that this does not wait for the last one.
    glNamedBufferData(
        patch_buffer_,
        static_cast<GLsizeiptr>(drawn_.size() * sizeof(DetailFrame::Drawn)), drawn_.data(),
        GL_STREAM_DRAW);

    const GLuint sky = sky_program_.id();
    const CameraBasis& basis = eye.basis;
    const double half_height = std::tan(orbit_fovy_deg * std::numbers::pi / 360.0);
    set_vec3(sky, "u_forward", basis.forward);
    set_vec3(sky, "u_right", basis.right * (half_height * aspect));
    set_vec3(sky, "u_up", basis.up * half_height);
    set_uniform(sky, "u_horizon_colour", sky_horizon_colour);
    glProgramUniform3fv(sky, glGetUniformLocation(sky, "u_zenith_colour"), 1, zenith_colour);

    const GLuint program = program_.id();
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    glProgramUniformMatrix4fv(program, uniform("u_mvp"), 1, GL_FALSE, mvp.data());
    glProgramUniform2i(program, uniform("u_anchor_cell"), view.anchor_cell.i,
                        view.anchor_cell.j);
    glProgramUniform1f(program, uniform("u_dx"), static_cast<float>(extent.dx));
    const MapExtent shown = shown_extent(extent);
    const vec3 south_west = anchor_position(shown, {0, 0}) - anchor;
    const vec3 north_east = anchor_position(shown, {shown.nx - 1, shown.ny - 1}) - anchor;
    glProgramUniform2f(program, uniform("u_shown_south_west"),
                       static_cast<float>(south_west.x), static_cast<float>(south_west.y));
    glProgramUniform2f(program, uniform("u_shown_north_east"),
                       static_cast<float>(north_east.x), static_cast<float>(north_east.y));
    glProgramUniform1i(program, uniform("u_top_level"), lod.top_level);
    glProgramUniform2f(program, uniform("u_lod_eye"), static_cast<float>(lod.eye.x - anchor.x),
                       static_cast<float>(lod.eye.y - anchor.y));
    glProgramUniform1f(program, uniform("u_lod_height"), static_cast<float>(lod.height_m));
    glProgramUniform1f(program, uniform("u_lod_range0"), static_cast<float>(lod.range0_m));
    glProgramUniform1f(program, uniform("u_sea_level"), static_cast<float>(map.sea_level_m()));
    glProgramUniform1f(program, uniform("u_ramp_low"),
                       static_cast<float>(map.colours_from_m()));
    glProgramUniform1f(program, uniform("u_exaggeration"), static_cast<float>(exaggeration));
    const double land_height = map.max_elevation_m() - map.colours_from_m();
    glProgramUniform1f(program, uniform("u_inverse_land_height"),
                       land_height > 0.0 ? static_cast<float>(1.0 / land_height) : 0.0f);
    glProgramUniform1i(program, uniform("u_has_water"), map.water_texture() != 0 ? 1 : 0);
    glProgramUniform1i(program, uniform("u_has_sediment"), map.sediment_texture() != 0 ? 1 : 0);
    glProgramUniform1i(program, uniform("u_has_gravel"), map.gravel_texture() != 0 ? 1 : 0);
    const Layers layers = map.drawn_layers();
    glProgramUniform1i(program, uniform("u_ground"), static_cast<int>(layers.ground));
    set_area_scale(program, extent.dx * extent.dx, map.max_drainage_area_m2());
    const bool rivers = layers.rivers && map.flow_texture() != 0;
    glProgramUniform1i(program, uniform("u_show_rivers"), rivers ? 1 : 0);
    glProgramUniform1f(program, uniform("u_river_threshold"),
                       static_cast<float>(map.river_threshold_m2()));
    const double discharge = map.discharge_per_m2();
    const double largest = map.max_drainage_area_m2() * discharge;  // m^3/s
    glProgramUniform1f(program, uniform("u_discharge_per_area"), static_cast<float>(discharge));
    glProgramUniform1f(program, uniform("u_river_widening"),
                       static_cast<float>(river_widest_factor(look)));
    glProgramUniform1f(program, uniform("u_river_line_share"),
                       static_cast<float>(river_line_share(look)));
    glProgramUniform1f(program, uniform("u_river_largest_half_width_cells"),
                       static_cast<float>(river_true_half_width_cells(largest, extent.dx)));
    glProgramUniform1f(program, uniform("u_river_largest_line_px"),
                       static_cast<float>(river_line_half_width_px(largest)));
    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    glProgramUniform3f(program, uniform("u_sun"), static_cast<float>(sun.east),
                       static_cast<float>(sun.north), static_cast<float>(sun.up));

    // Relative to the anchor, as the vertices are.
    set_vec3(program, "u_eye", eye.position - anchor);

    glViewport(0, 0, viewport.width, viewport.height);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao_);
    // The sky first, over every pixel and without depth.
    glDisable(GL_DEPTH_TEST);
    glUseProgram(sky);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    begin_reversed_depth();  // also for the clear, which needs the depth mask
    clear_reversed_depth();
    // terrain.vert's four sides of THE CUT. Off again below: nothing else sets them.
    for (GLenum side = 0; side < 4; ++side) {
        glEnable(GL_CLIP_DISTANCE0 + side);
    }
    glUseProgram(program);
    glBindTextureUnit(0, map.elevation_texture());
    glBindTextureUnit(1, map.water_texture());  // 0 unbinds
    glBindTextureUnit(2, map.area_texture());
    glBindTextureUnit(3, map.flow_texture());
    glBindTextureUnit(4, map.sediment_texture());
    glBindTextureUnit(5, tile_textures_[0]);
    glBindTextureUnit(6, tile_textures_[1]);
    glBindTextureUnit(7, tile_textures_[2]);
    glBindTextureUnit(8, map.gravel_texture());
    glBindTextureUnit(9, map.ground_texture(layers.ground));
    glBindTextureUnit(10, map.nearby_area_texture());
    glDrawElementsInstanced(GL_TRIANGLES, patch_indices, GL_UNSIGNED_SHORT, nullptr,
                            static_cast<GLsizei>(drawn_.size()));
    glBindVertexArray(0);
    glUseProgram(0);
    for (GLenum side = 0; side < 4; ++side) {
        glDisable(GL_CLIP_DISTANCE0 + side);
    }
    end_reversed_depth();
    return {.patches = static_cast<int>(drawn_.size()),
            .detail = frame.stats,
            .tiles_cached = tiles_.size(),
            .no_room_on_gpu = no_room_on_gpu,
            .tiles_ms = tiles_ms,
            .rivers = rivers ? std::optional(look) : std::nullopt};
}

}  // namespace lm
