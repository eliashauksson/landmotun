#include "render/map_view.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

#include "core/parallel.hpp"
#include "core/view3d.hpp"
#include "render/gl_context.hpp"
#include "sim/geology.hpp"
#include "sim/hillshade.hpp"

namespace lm {
namespace {

void require_fits(const Field2D<double>& z, GLenum limit_name, const char* what) {
    GLint limit = 0;
    glGetIntegerv(limit_name, &limit);
    if (z.nx() > limit || z.ny() > limit) {
        throw std::runtime_error("a " + std::to_string(z.nx()) + " x " + std::to_string(z.ny()) +
                                 " map is too large: " + what + " is limited to " +
                                 std::to_string(limit) + " per side on this GPU");
    }
}

// The map is coloured by drawing into a texture of its own size.
bool can_draw_into(int nx, int ny) {
    GLint width = 0;
    GLint height = 0;
    GLint viewport[2] = {0, 0};
    glGetIntegerv(GL_MAX_FRAMEBUFFER_WIDTH, &width);
    glGetIntegerv(GL_MAX_FRAMEBUFFER_HEIGHT, &height);
    glGetIntegerv(GL_MAX_VIEWPORT_DIMS, viewport);
    return nx <= std::min(width, viewport[0]) && ny <= std::min(height, viewport[1]);
}

// Sets texels[k] = value(k) for every texel of a vector or span, on any threads
// (core/parallel.hpp).
template <typename Texels, typename Value>
void set_texels(Texels&& texels, Value value) {
    parallel_for(texels.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            texels[k] = value(k);
        }
    });
}

float finite_float(double v) {
    const float texel = static_cast<float>(v);
    if (!std::isfinite(texel)) {
        throw std::invalid_argument("MapRenderer: value is not finite as a float");
    }
    return texel;
}

// The field as floats for the GPU, row j = 0 (south) first.
std::vector<float> float_texels(const Field2D<double>& field) {
    const auto values = field.values();
    std::vector<float> texels(field.size());
    set_texels(texels, [&](std::size_t k) { return finite_float(values[k]); });
    return texels;
}

// 1 on hard rock (a k factor below 1), else 0: decided on the doubles, since a
// factor just below 1 rounds to 1 as a float.
std::vector<float> hardness_texels(const Field2D<double>& k_factor) {
    const auto values = k_factor.values();
    std::vector<float> texels(k_factor.size());
    set_texels(texels, [&](std::size_t k) { return is_hard_rock(values[k]) ? 1.0f : 0.0f; });
    return texels;
}

// Each cell's water value (core/view3d.hpp, drawn_water, SHALLOW LAKES), as floats. A
// lake is never so shallow that its depth rounds to 0 as a float: a depth is a
// difference of two heights, far above the smallest float.
std::vector<float> water_texels(const DepressionFill& fill) {
    const auto depth = fill.lake_depth.values();
    const auto sea = fill.sea.values();
    std::vector<float> texels(fill.lake_depth.size());
    set_texels(texels, [&](std::size_t k) {
        return finite_float(drawn_water(depth[k], sea[k] != 0));
    });
    return texels;
}

// Each cell's link byte (core/river_lines.hpp, RIVERS).
Field2D<std::uint8_t> link_bytes(const DepressionFill& fill,
                                 const Field2D<std::uint32_t>& receiver) {
    const auto depth = fill.lake_depth.values();
    const auto sea = fill.sea.values();
    const auto to = receiver.values();
    const auto width = static_cast<std::size_t>(receiver.nx());
    const auto water = [&](std::size_t k) { return drawn_water(depth[k], sea[k] != 0); };
    Field2D<std::uint8_t> links(receiver.nx(), receiver.ny(), receiver.dx());
    set_texels(links.values(), [&](std::size_t k) {
        const std::size_t r = to[k];
        if (r >= to.size()) {
            throw std::invalid_argument("MapRenderer: a receiver is outside the grid");
        }
        return river_link_byte(
            static_cast<int>(r % width) - static_cast<int>(k % width),
            static_cast<int>(r / width) - static_cast<int>(k / width), water(k), water(r));
    });
    return links;
}

// Each cell's share of the gravel tint in 255ths, 0 everywhere without a field.
std::vector<std::uint8_t> gravel_texels(const Field2D<double>& gravel, std::size_t cells) {
    std::vector<std::uint8_t> texels(cells);
    if (!gravel.empty()) {
        const auto values = gravel.values();
        set_texels(texels, [&](std::size_t k) {
            return static_cast<std::uint8_t>(
                std::lround(255.0f * std::clamp(finite_float(values[k]), 0.0f, 1.0f)));
        });
    }
    return texels;
}

// A texture of the given internal format whose texel (i, j) is cell (i, j), or 0
// if it cannot be made, with the GL error in error. Call with the GL error flags
// clear.
GLuint make_cell_texture(int nx, int ny, GLenum internal_format, GLenum format, GLenum type,
                         const void* texels, GLenum& error) {
    GLuint texture = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    // One level only. The default minifying filter wants mipmaps, and a
    // texture without them would read as zero, so set both filters (an integer
    // texture needs them nearest).
    glTextureStorage2D(texture, 1, internal_format, nx, ny);
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // Rows are packed tightly. Field2D's row j = 0 (south) becomes texture
    // row 0, so texelFetch(ivec2(i, j)) reads cell (i, j).
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTextureSubImage2D(texture, 0, 0, 0, nx, ny, format, type, texels);
    error = glGetError();
    if (error != GL_NO_ERROR) {
        glDeleteTextures(1, &texture);
        clear_gl_errors();
        return 0;
    }
    return texture;
}

GLuint make_float_texture(int nx, int ny, const std::vector<float>& texels, GLenum& error) {
    return make_cell_texture(nx, ny, GL_R32F, GL_RED, GL_FLOAT, texels.data(), error);
}

GLuint make_link_texture(const Field2D<std::uint8_t>& links, GLenum& error) {
    return make_cell_texture(links.nx(), links.ny(), GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
                             links.values().data(), error);
}

// A texel a block (core/river_lines.hpp, NEARBY).
GLuint make_nearby_texture(const Field2D<float>& areas, GLenum& error) {
    return make_cell_texture(areas.nx(), areas.ny(), GL_R32F, GL_RED, GL_FLOAT,
                             areas.values().data(), error);
}

// Levels in a full mip chain: each halves the size, down to 1 x 1.
GLsizei mip_levels(int nx, int ny) {
    GLsizei levels = 1;
    for (int side = std::max(nx, ny); side > 1; side /= 2) {
        ++levels;
    }
    return levels;
}

}  // namespace

void set_colour_scales(unsigned program) {
    static_assert(static_cast<int>(GroundColour::natural) == 0 &&
                  static_cast<int>(GroundColour::area) == 1 &&
                  static_cast<int>(GroundColour::uplift) == 2 &&
                  static_cast<int>(GroundColour::sediment) == 3 &&
                  static_cast<int>(GroundColour::hardness) == 4);  // as the shaders have them
    set_uniform(program, "u_sediment_low", sediment_scale_low_m);
    set_uniform(program, "u_inverse_log_sediment_span",
                1.0 / std::log(sediment_scale_high_m / sediment_scale_low_m));
    set_uniform(program, "u_ground_light_share", ground_light_share);
    set_uniform(program, "u_river_on_dark_colour", river_on_dark_colour);
    set_uniform(program, "u_river_on_light_colour", river_on_light_colour);
    set_uniform(program, "u_river_on_rock_colour", river_on_rock_colour);
    set_uniform(program, "u_river_colour_cut", river_colour_cut);
}

void set_area_scale(unsigned program, double cell_area_m2, double largest_area_m2) {
    const double log_span =
        largest_area_m2 > cell_area_m2 ? std::log(largest_area_m2 / cell_area_m2) : 0.0;
    set_uniform(program, "u_cell_area", cell_area_m2);
    set_uniform(program, "u_inverse_log_area_span", log_span > 0.0 ? 1.0 / log_span : 0.0);
}

MapRenderer::MapRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "map.vert", shader_dir / "map.frag") {
    glCreateVertexArrays(1, &vao_);
    set_colour_scales(program_.id());
}

MapRenderer::~MapRenderer() {
    glDeleteTextures(1, &texture_);  // zero is ignored
    glDeleteTextures(1, &colour_texture_);
    glDeleteTextures(1, &water_texture_);
    glDeleteTextures(1, &area_texture_);
    glDeleteTextures(1, &flow_texture_);
    glDeleteTextures(1, &nearby_area_texture_);
    glDeleteTextures(1, &uplift_texture_);
    glDeleteTextures(1, &sediment_texture_);
    glDeleteTextures(1, &hardness_texture_);
    glDeleteTextures(1, &gravel_texture_);
    glDeleteVertexArrays(1, &vao_);
}

void MapRenderer::upload(const Field2D<double>& z, const DepressionFill& fill,
                         const Field2D<double>& drainage_area_m2,
                         const Field2D<std::uint32_t>& receiver,
                         const Field2D<double>& uplift_factor,
                         const Field2D<double>& sediment,
                         const Field2D<double>& k_factor, double discharge_per_m2,
                         const Field2D<double>& gravel, double colours_from_m) {
    if (z.empty()) {
        throw std::invalid_argument("MapRenderer: field is empty");
    }
    if (!(std::isfinite(discharge_per_m2) && discharge_per_m2 >= 0.0)) {
        throw std::invalid_argument("MapRenderer: the discharge must be finite and >= 0");
    }
    if (!std::isfinite(colours_from_m)) {
        throw std::invalid_argument("MapRenderer: the colours must start at a finite height");
    }
    const auto same_size = [&z](const auto& field) {
        return field.nx() == z.nx() && field.ny() == z.ny();
    };
    if (!(same_size(fill.lake_depth) && same_size(fill.sea) && same_size(drainage_area_m2) &&
          same_size(receiver) && same_size(sediment) &&
          (uplift_factor.empty() || same_size(uplift_factor)) &&
          (k_factor.empty() || same_size(k_factor)) &&
          (gravel.empty() || same_size(gravel)))) {
        throw std::invalid_argument(
            "MapRenderer: the water, drainage, uplift, sediment, hardness or gravel map is on "
            "a different grid");
    }
    require_fits(z, GL_MAX_TEXTURE_SIZE, "a texture");

    std::vector<float> texels = float_texels(z);
    // The range comes from the doubles, as in colour_pixels().
    HeightRange heights;
    double area_max = 0.0;
    parallel_invoke(
        [&] { heights = height_range(z); },
        [&] {
            area_max = *std::max_element(drainage_area_m2.values().begin(),
                                         drainage_area_m2.values().end());
        });

    clear_gl_errors();
    GLenum error = GL_NO_ERROR;
    const GLuint texture = make_float_texture(z.nx(), z.ny(), texels, error);
    if (texture == 0) {
        throw std::runtime_error("MapRenderer: could not create the texture (GL error " +
                                 std::to_string(error) + ")");
    }
    // Freed: up to 1 GiB, not needed from here on. (`= {}` would keep the
    // memory.)
    std::vector<float>().swap(texels);

    // Any may be 0: the map is then shown without what it is for. Without the
    // water texture the shader could not tell sea from land, so drainage is
    // then left out too. Each temporary copy is freed before the next is made.
    GLuint water = 0;
    GLuint area = 0;
    GLuint nearby = 0;
    GLuint flow = 0;
    GLuint uplift = 0;
    GLuint loose = 0;
    GLuint hardness = 0;
    GLuint pale = 0;
    try {
        water = make_float_texture(z.nx(), z.ny(), water_texels(fill), error);
        if (water != 0) {
            area = make_float_texture(z.nx(), z.ny(), float_texels(drainage_area_m2), error);
        }
        if (area != 0) {
            const Field2D<std::uint8_t> links = link_bytes(fill, receiver);
            nearby = make_nearby_texture(nearby_river_areas(links, drainage_area_m2), error);
            flow = nearby != 0 ? make_link_texture(links, error) : 0;
        }
        if (!uplift_factor.empty()) {
            uplift = make_float_texture(z.nx(), z.ny(), float_texels(uplift_factor), error);
        }
        loose = make_float_texture(z.nx(), z.ny(), float_texels(sediment), error);
        if (!k_factor.empty()) {
            hardness = make_float_texture(z.nx(), z.ny(), hardness_texels(k_factor), error);
        }
        pale = make_cell_texture(z.nx(), z.ny(), GL_R8, GL_RED, GL_UNSIGNED_BYTE,
                                 gravel_texels(gravel, z.size()).data(), error);
    } catch (...) {
        glDeleteTextures(1, &texture);
        glDeleteTextures(1, &water);
        glDeleteTextures(1, &area);
        glDeleteTextures(1, &flow);
        glDeleteTextures(1, &nearby);
        glDeleteTextures(1, &uplift);
        glDeleteTextures(1, &loose);
        glDeleteTextures(1, &hardness);
        glDeleteTextures(1, &pale);
        throw;
    }

    Source next{texture,
                0,
                water,
                area,
                uplift,
                loose,
                hardness,
                map_extent(z),
                heights.min_m,
                heights.max_m,
                area_max,
                colours_from_m};
    next.colour = make_colour_texture(next);

    glDeleteTextures(1, &texture_);
    glDeleteTextures(1, &colour_texture_);
    glDeleteTextures(1, &water_texture_);
    glDeleteTextures(1, &area_texture_);
    glDeleteTextures(1, &flow_texture_);
    glDeleteTextures(1, &nearby_area_texture_);
    glDeleteTextures(1, &uplift_texture_);
    glDeleteTextures(1, &sediment_texture_);
    glDeleteTextures(1, &hardness_texture_);
    glDeleteTextures(1, &gravel_texture_);
    flow_texture_ = flow;  // only the 3D view reads these three
    nearby_area_texture_ = nearby;
    gravel_texture_ = pale;
    uplift_texture_ = next.uplift;
    sediment_texture_ = next.sediment;
    hardness_texture_ = next.hardness;
    texture_ = next.elevation;
    colour_texture_ = next.colour;
    water_texture_ = next.water;
    area_texture_ = next.area;
    extent_ = next.extent;
    z_min_ = next.z_min;
    z_max_ = next.z_max;
    area_max_ = next.area_max;
    sea_level_m_ = fill.sea_level_m;
    colours_from_m_ = next.colours_from;
    discharge_per_m2_ = discharge_per_m2;
    ++generation_;
}

void MapRenderer::set_wanted(Layers wanted) {
    const Layers before = drawn_layers();
    wanted_ = wanted;
    if (drawn_layers() != before) {
        remake_colour_texture();
    }
}

void MapRenderer::set_show_water(bool show) {
    set_wanted({.water = show, .rivers = wanted_.rivers, .ground = wanted_.ground});
}

void MapRenderer::set_ground_colour(GroundColour ground) {
    set_wanted({.water = wanted_.water, .rivers = wanted_.rivers, .ground = ground});
}

void MapRenderer::set_show_rivers(bool show) {
    set_wanted({.water = wanted_.water, .rivers = show, .ground = wanted_.ground});
}

void MapRenderer::set_river_threshold_m2(double area_m2) {
    if (!(std::isfinite(area_m2) && area_m2 > 0.0)) {
        throw std::invalid_argument("MapRenderer: the river threshold must be above 0");
    }
    if (area_m2 == river_threshold_m2_) {
        return;
    }
    river_threshold_m2_ = area_m2;
    if (drawn_layers().rivers) {
        remake_colour_texture();
    }
}

void MapRenderer::remake_colour_texture() {
    // The old copy goes first: it shows the wrong setting, and its memory may
    // be needed for the new one.
    glDeleteTextures(1, &colour_texture_);
    colour_texture_ = 0;
    clear_gl_errors();
    colour_texture_ = make_colour_texture(current());
}

// Failure is not an error: the map then draws one cell per pixel at every zoom.
// This happens at 16384 x 16384 on Intel Iris Xe (Mesa 26.1.6), which refuses
// an RGBA8 texture with mipmaps of that size. The refusal is reported as
// GL_OUT_OF_MEMORY. The GL specification leaves the context's state undefined
// after that error; carrying on relies on the driver rejecting the one call and
// nothing else, as Mesa does.
unsigned MapRenderer::make_colour_texture(const Source& source) const {
    const int nx = source.extent.nx;
    const int ny = source.extent.ny;
    if (!can_draw_into(nx, ny)) {
        return 0;
    }
    GLuint colour = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &colour);
    glTextureStorage2D(colour, mip_levels(nx, ny), GL_RGBA8, nx, ny);
    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1, &colour);
        clear_gl_errors();
        return 0;
    }
    // Averaging is done on these display values, not on linear light, which
    // darkens strong contrasts a little. Good enough for a preview.
    glTextureParameteri(colour, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(colour, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // The default wraps around, which would blend opposite edges of the map.
    glTextureParameteri(colour, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(colour, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Level 0 is the shader's own output, one pixel per cell. Framebuffer row 0
    // is texture row 0, so cell (i, j) lands in texel (i, j).
    GLuint framebuffer = 0;
    glCreateFramebuffers(1, &framebuffer);
    glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT0, colour, 0);
    const bool complete = glCheckNamedFramebufferStatus(framebuffer, GL_FRAMEBUFFER) ==
                          GL_FRAMEBUFFER_COMPLETE;
    if (complete) {
        const ViewportPx cells{nx, ny};
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        draw_pass(source, false, wanted_, fit_view(source.extent, cells), cells, 0.0f, 0.0f,
                  0.0f);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glGenerateTextureMipmap(colour);
    }
    glDeleteFramebuffers(1, &framebuffer);

    if (glGetError() != GL_NO_ERROR || !complete) {
        glDeleteTextures(1, &colour);
        clear_gl_errors();
        return 0;
    }
    return colour;
}

MapRenderer::Source MapRenderer::current() const {
    return {texture_,        colour_texture_,   water_texture_,    area_texture_,
            uplift_texture_, sediment_texture_, hardness_texture_, extent_,
            z_min_,          z_max_,            area_max_,         colours_from_m_};
}

unsigned MapRenderer::ground_texture(const Source& source, GroundColour ground) {
    switch (ground) {
        case GroundColour::natural: return 0;
        case GroundColour::area: return source.area;
        case GroundColour::uplift: return source.uplift;
        case GroundColour::sediment: return source.sediment;
        case GroundColour::hardness: return source.hardness;
    }
    return 0;
}

Layers MapRenderer::drawn(const Source& source, Layers wanted) {
    const GroundColour ground =
        ground_texture(source, wanted.ground) != 0 ? wanted.ground : GroundColour::natural;
    return {.water = wanted.water && source.water != 0,
            .rivers = wanted.rivers && source.area != 0 && ground != GroundColour::area,
            .ground = ground};
}

void MapRenderer::draw(const View2D& view, ViewportPx viewport, float background_r,
                       float background_g, float background_b) const {
    if (texture_ == 0) {
        return;
    }
    // More than one cell per pixel: average, to avoid shimmer, if there is a
    // colour texture to average from.
    const bool average = colour_texture_ != 0 && view.metres_per_pixel > extent_.dx;
    draw_pass(current(), average, wanted_, view, viewport, background_r, background_g,
              background_b);
}

void MapRenderer::draw_pass(const Source& source, bool use_colour_texture, Layers layers,
                            const View2D& view, ViewportPx viewport, float background_r,
                            float background_g, float background_b) const {
    // The shader works in cell units: cell = floor(origin + pixel * step). Doing
    // the large subtraction here, in double, and passing the origin as a whole
    // cell and an offset keeps the shader's floats precise.
    const WorldPoint corner = pixel_to_world(view, viewport, 0.0, 0.0);
    const MapExtent& extent = source.extent;
    const double cell_origin_x = (corner.x - extent.origin_x) / extent.dx;
    const double cell_origin_y = (corner.y - extent.origin_y) / extent.dx;
    const double whole_x = std::floor(cell_origin_x);
    const double whole_y = std::floor(cell_origin_y);
    // A view can be panned arbitrarily far; clamped, its cells stay off the map and
    // fit an int.
    const auto as_cell = [](double whole) {
        return static_cast<int>(std::clamp(whole, -1e9, 1e9));
    };
    const double cells_per_pixel = view.metres_per_pixel / extent.dx;

    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    layers = use_colour_texture ? Layers{} : drawn(source, layers);
    // With water shown, the height colours start where they do in 3D.
    const double ramp_low = layers.water ? source.colours_from : source.z_min;
    const double ramp_span = source.z_max - ramp_low;

    const GLuint program = program_.id();
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    glProgramUniform2i(program, uniform("u_origin_cell"), as_cell(whole_x), as_cell(whole_y));
    glProgramUniform2f(program, uniform("u_origin_offset"),
                       static_cast<float>(cell_origin_x - whole_x),
                       static_cast<float>(cell_origin_y - whole_y));
    glProgramUniform1f(program, uniform("u_cells_per_pixel"),
                       static_cast<float>(cells_per_pixel));
    glProgramUniform1f(program, uniform("u_dx"), static_cast<float>(extent.dx));
    glProgramUniform1f(program, uniform("u_ramp_low"), static_cast<float>(ramp_low));
    // Zero for a flat map, or one with no land to colour, which then takes the
    // lowest colour.
    glProgramUniform1f(program, uniform("u_inverse_ramp_span"),
                       ramp_span > 0.0 ? static_cast<float>(1.0 / ramp_span) : 0.0f);
    glProgramUniform3f(program, uniform("u_sun"), static_cast<float>(sun.east),
                       static_cast<float>(sun.north), static_cast<float>(sun.up));
    glProgramUniform3f(program, uniform("u_background"), background_r, background_g,
                       background_b);
    glProgramUniform1i(program, uniform("u_use_colour_texture"), use_colour_texture ? 1 : 0);
    glProgramUniform1i(program, uniform("u_show_water"), layers.water ? 1 : 0);
    glProgramUniform1i(program, uniform("u_show_rivers"), layers.rivers ? 1 : 0);
    glProgramUniform1i(program, uniform("u_ground"), static_cast<int>(layers.ground));
    glProgramUniform1f(program, uniform("u_river_threshold"),
                       static_cast<float>(river_threshold_m2_));
    set_area_scale(program, extent.dx * extent.dx, source.area_max);

    glViewport(0, 0, viewport.width, viewport.height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DITHER);  // the bytes should be the nearest to the shader's output
    glUseProgram(program);
    glBindVertexArray(vao_);
    glBindTextureUnit(0, source.elevation);
    // Unbound unless read: while upload() colours the map, this texture is
    // being drawn into.
    glBindTextureUnit(1, use_colour_texture ? source.colour : 0);
    glBindTextureUnit(2, source.water);
    glBindTextureUnit(3, source.area);
    glBindTextureUnit(4, ground_texture(source, layers.ground));
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
}

std::vector<std::uint8_t> MapRenderer::render_one_pixel_per_cell(Layers layers) const {
    if (texture_ == 0) {
        throw std::runtime_error("MapRenderer: no map uploaded");
    }
    const int nx = extent_.nx;
    const int ny = extent_.ny;
    const ViewportPx viewport{nx, ny};
    const std::size_t row_bytes = 3 * static_cast<std::size_t>(nx);
    // The background is magenta, which no map colour is: a stray one shows.
    std::vector<std::uint8_t> pixels =
        draw_offscreen(nx, ny, false, [&] {
            draw_pass(current(), false, layers, fit_view(extent_, viewport), viewport, 1.0f,
                      0.0f, 1.0f);
        }).rgb;

    // glReadPixels returns the bottom (south) row first; images are north-up.
    for (int row = 0; row < ny / 2; ++row) {
        const auto top = pixels.begin() + static_cast<std::ptrdiff_t>(row_bytes) * row;
        const auto bottom =
            pixels.begin() + static_cast<std::ptrdiff_t>(row_bytes) * (ny - 1 - row);
        std::swap_ranges(top, top + static_cast<std::ptrdiff_t>(row_bytes), bottom);
    }
    return pixels;
}

}  // namespace lm
