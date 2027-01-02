#include "render/map_view.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "render/gl_context.hpp"
#include "sim/hillshade.hpp"

namespace lm {
namespace {

void require_fits(const MapExtent& map) {
    GLint limit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if (map.nx > limit || map.ny > limit) {
        throw std::runtime_error("a " + std::to_string(map.nx) + " x " + std::to_string(map.ny) +
                                 " map is too large: a texture is limited to " +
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

// An array of a map's texels and the texture that it goes to.
struct SentArray {
    GLuint* texture = nullptr;  // 0 until it is made, and if it cannot be made
    std::function<GLuint()> take_spare;  // one of the same size and format, or 0
    std::vector<const GLuint*> needs;  // without one of these it is left out
    int nx = 0;
    int ny = 0;
    GLenum internal_format = 0;
    GLenum format = 0;
    GLenum type = 0;
    std::size_t texel_bytes = 0;
    const std::byte* texels = nullptr;
    std::function<void()> free_texels;
};

// How many of the rows that are left go into so many bytes: at least one.
int rows_within(std::size_t bytes, std::size_t row_bytes, int rows_left) {
    return static_cast<int>(
        std::clamp<std::size_t>(bytes / row_bytes, 1, static_cast<std::size_t>(rows_left)));
}

// Makes the array's texture, still without its texels, or takes a spare one. Whether it could
// is for glGetError.
void make_texture(const SentArray& array) {
    if ((*array.texture = array.take_spare()) != 0) {
        return;
    }
    glCreateTextures(GL_TEXTURE_2D, 1, array.texture);
    // One level only. The default minifying filter wants mipmaps, and a
    // texture without them would read as zero, so set both filters (an integer
    // texture needs them nearest).
    glTextureStorage2D(*array.texture, 1, array.internal_format, array.nx, array.ny);
    glTextureParameteri(*array.texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(*array.texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

// Copies rows of the array. Row j = 0 (south) of a Field2D becomes texture row 0, so
// texelFetch(ivec2(i, j)) reads cell (i, j).
void send_rows(const SentArray& array, int first, int count) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);  // rows are packed tightly
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    const std::size_t row_bytes = static_cast<std::size_t>(array.nx) * array.texel_bytes;
    glTextureSubImage2D(*array.texture, 0, 0, first, array.nx, count, array.format, array.type,
                        array.texels + static_cast<std::size_t>(first) * row_bytes);
}

// Levels in a full mip chain: each halves the size, down to 1 x 1.
GLsizei mip_levels(int nx, int ny) {
    GLsizei levels = 1;
    for (int side = std::max(nx, ny); side > 1; side /= 2) {
        ++levels;
    }
    return levels;
}

// Whether no GL call has failed since the flags were cleared, and nothing else has (ok). If
// not, deletes the texture and clears the flags.
bool keep_without_error(GLuint texture, bool ok = true) {
    if (ok && glGetError() == GL_NO_ERROR) {
        return true;
    }
    glDeleteTextures(1, &texture);
    clear_gl_errors();
    return false;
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

void MapRenderer::delete_textures(Source& source) {
    for (GLuint* texture :
         {&source.elevation, &source.colour, &source.water, &source.area, &source.flow,
          &source.nearby, &source.uplift, &source.sediment, &source.hardness, &source.gravel}) {
        glDeleteTextures(1, texture);  // zero is ignored
        *texture = 0;
    }
}

// A map on its way to the GPU. Its textures are its own until show().
struct MapRenderer::Sending {
    MapTexels texels;
    Source map;
    std::vector<SentArray> arrays;  // they point into texels and map
    std::size_t array = 0;          // the one being sent
    int rows = 0;                   // of it that are sent, or of the coloured copy that are drawn
    // What the coloured copy is being made with. Unset before it is begun.
    std::optional<Layers> coloured;
    double coloured_threshold_m2 = 0.0;
    bool ready = false;
    MapRenderer& renderer;

    Sending(MapTexels&& sent, MapRenderer& owner) : texels(std::move(sent)), renderer(owner) {}
    ~Sending() { delete_textures(map); }
    Sending(const Sending&) = delete;
    Sending& operator=(const Sending&) = delete;

    // Adds the array of these texels, unless there are none.
    template <typename Texel>
    void add(std::vector<Texel>& values, GLuint Source::*kind, std::vector<const GLuint*> needs,
             GLenum internal_format) {
        // Assigned from a new one, which frees the memory.
        add(std::span<const Texel>(values), map.extent.nx, map.extent.ny, kind,
            std::move(needs), internal_format, GL_RED,
            [&values] { values = std::vector<Texel>(); });
    }
    template <typename Texel>
    void add(Field2D<Texel>& values, GLuint Source::*kind, std::vector<const GLuint*> needs,
             GLenum internal_format, GLenum format) {
        add(std::span<const Texel>(values.values()), values.nx(), values.ny(), kind,
            std::move(needs), internal_format, format, [&values] { values = Field2D<Texel>(); });
    }

private:
    template <typename Texel>
    void add(std::span<const Texel> values, int nx, int ny, GLuint Source::*kind,
             std::vector<const GLuint*> needs, GLenum internal_format, GLenum format,
             std::function<void()> free_texels) {
        if (values.empty()) {
            return;
        }
        arrays.push_back({.texture = &(map.*kind),
                          .take_spare = [this, kind] { return renderer.take_spare(kind); },
                          .needs = std::move(needs),
                          .nx = nx,
                          .ny = ny,
                          .internal_format = internal_format,
                          .format = format,
                          .type = std::is_same_v<Texel, float> ? GL_FLOAT : GL_UNSIGNED_BYTE,
                          .texel_bytes = sizeof(Texel),
                          .texels = std::as_bytes(values).data(),
                          .free_texels = std::move(free_texels)});
    }
};

MapRenderer::~MapRenderer() {
    delete_textures(shown_);
    delete_textures(spare_);
    glDeleteVertexArrays(1, &vao_);
}

void MapRenderer::upload(MapTexels&& texels) {
    begin(std::move(texels));
    while (!send(std::numeric_limits<std::size_t>::max())) {
    }
    show();
}

void MapRenderer::begin(MapTexels&& texels) {
    sending_.reset();
    require_fits(texels.extent);
    sending_ = std::make_unique<Sending>(std::move(texels), *this);
    Sending& next = *sending_;
    MapTexels& sent = next.texels;
    Source& map = next.map;
    map.extent = sent.extent;
    map.z_min = sent.heights.min_m;
    map.z_max = sent.heights.max_m;
    map.area_max = sent.area_max_m2;
    map.colours_from = sent.colours_from_m;
    map.sea_level_m = sent.sea_level_m;
    map.discharge_per_m2 = sent.discharge_per_m2;
    // Without the water texture the shader could not tell sea from land, so drainage is
    // then left out too.
    next.add(sent.elevation, &Source::elevation, {}, GL_R32F);
    next.add(sent.water, &Source::water, {}, GL_R32F);
    next.add(sent.area, &Source::area, {&map.water}, GL_R32F);
    next.add(sent.nearby, &Source::nearby, {&map.area}, GL_R32F, GL_RED);
    next.add(sent.links, &Source::flow, {&map.nearby}, GL_R8UI, GL_RED_INTEGER);
    next.add(sent.uplift, &Source::uplift, {}, GL_R32F);
    next.add(sent.sediment, &Source::sediment, {}, GL_R32F);
    next.add(sent.hardness, &Source::hardness, {}, GL_R32F);
    next.add(sent.gravel, &Source::gravel, {}, GL_R8);
}

bool MapRenderer::send(std::size_t most_bytes) {
    if (!sending_) {
        throw std::logic_error("MapRenderer: no map to send");
    }
    clear_gl_errors();
    std::size_t left = std::max<std::size_t>(most_bytes, 1);
    if (!send_arrays(left)) {
        return false;
    }
    return colour_sent(left);
}

// Sends at least a row, and returns whether all the arrays are there.
bool MapRenderer::send_arrays(std::size_t& left) {
    Sending& next = *sending_;
    for (; next.array < next.arrays.size(); ++next.array, next.rows = 0) {
        const SentArray& array = next.arrays[next.array];
        const bool wanted =
            std::ranges::all_of(array.needs, [](const GLuint* other) { return *other != 0; });
        if (wanted) {
            if (left == 0) {
                return false;
            }
            if (next.rows == 0) {
                make_texture(array);
            }
            const std::size_t row_bytes = static_cast<std::size_t>(array.nx) * array.texel_bytes;
            const int rows = rows_within(left, row_bytes, array.ny - next.rows);
            send_rows(array, next.rows, rows);
            next.rows += rows;
            left -= std::min(left, static_cast<std::size_t>(rows) * row_bytes);
            if (const GLenum error = glGetError(); error != GL_NO_ERROR) {
                clear_gl_errors();
                glDeleteTextures(1, array.texture);
                *array.texture = 0;  // the map is then shown without what it is for
                if (array.texture == &next.map.elevation) {
                    sending_.reset();
                    throw std::runtime_error(
                        "MapRenderer: could not create the texture (GL error " +
                        std::to_string(error) + ")");
                }
            } else if (next.rows < array.ny) {
                return false;
            }
        }
        array.free_texels();
    }
    return true;
}

// Draws at least a row of the coloured copy, and returns whether the map is ready. A cell counts
// as the bytes of its colour.
bool MapRenderer::colour_sent(std::size_t left) {
    Sending& next = *sending_;
    // The uplift that goes on belongs to the map on screen until show().
    Source map = next.map;
    if (next.texels.same_uplift) {
        map.uplift = shown_.uplift;
    }
    const auto begin_again = [&] {
        glDeleteTextures(1, &next.map.colour);
        next.map.colour = 0;
        next.coloured.reset();
        next.rows = 0;
        next.ready = false;
    };
    // What is drawn was changed on the way.
    if (next.coloured && !colours_are_wanted()) {
        begin_again();
    }
    if (next.ready) {
        return true;
    }
    if (left == 0) {
        return false;
    }
    if (!next.coloured) {
        next.coloured = drawn(map, wanted_);
        next.coloured_threshold_m2 = river_threshold_m2_;
        next.map.colour = take_spare(&Source::colour);
        if (next.map.colour == 0) {
            next.map.colour = begin_colour_texture(map.extent);
        }
        next.rows = 0;
    }
    if (next.map.colour != 0) {
        map.colour = next.map.colour;
        const int ny = map.extent.ny;
        if (next.rows < ny) {
            const std::size_t row_bytes = 4 * static_cast<std::size_t>(map.extent.nx);
            const int rows = rows_within(left, row_bytes, ny - next.rows);
            if (!draw_colour_rows(map, next.rows, rows)) {
                next.map.colour = 0;
            }
            next.rows += rows;
            left -= std::min(left, static_cast<std::size_t>(rows) * row_bytes);
            if (next.map.colour != 0 && (next.rows < ny || left == 0)) {
                return false;  // the smaller copies are made in a frame of their own
            }
        }
        if (next.map.colour != 0 && !finish_colour_texture(next.map.colour)) {
            next.map.colour = 0;
        }
    }
    next.ready = true;
    return true;
}

bool MapRenderer::colours_are_wanted() const {
    // The uplift that goes on belongs to the map on screen until show().
    Source map = sending_->map;
    if (sending_->texels.same_uplift) {
        map.uplift = shown_.uplift;
    }
    return sending_->coloured == drawn(map, wanted_) &&
           sending_->coloured_threshold_m2 == river_threshold_m2_;
}

void MapRenderer::show() {
    if (!sending_ || !sending_->ready || !colours_are_wanted()) {
        throw std::logic_error("MapRenderer: the map is not ready");
    }
    Source& next = sending_->map;
    if (sending_->texels.same_uplift) {
        std::swap(next.uplift, shown_.uplift);
    }
    std::swap(shown_, next);
    if (keeps_textures_) {
        std::swap(spare_, next);
    }
    sending_.reset();  // with the textures of the old map, or what was still spare
    ++generation_;
}

void MapRenderer::keep_textures(bool keep) {
    keeps_textures_ = keep;
    if (!keep) {
        delete_textures(spare_);
    }
}

unsigned MapRenderer::take_spare(unsigned Source::*kind) {
    const MapExtent& next = sending_->map.extent;
    if (spare_.extent.nx != next.nx || spare_.extent.ny != next.ny) {
        return 0;
    }
    return std::exchange(spare_.*kind, 0);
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
    glDeleteTextures(1, &shown_.colour);
    shown_.colour = 0;
    clear_gl_errors();
    shown_.colour = begin_colour_texture(shown_.extent);
    if (shown_.colour != 0 && !(draw_colour_rows(shown_, 0, shown_.extent.ny) &&
                                finish_colour_texture(shown_.colour))) {
        shown_.colour = 0;
    }
}

// Failure is not an error: the map then draws one cell per pixel at every zoom.
// This happens at 16384 x 16384 on Intel Iris Xe (Mesa 26.1.6), which refuses
// an RGBA8 texture with mipmaps of that size. The refusal is reported as
// GL_OUT_OF_MEMORY. The GL specification leaves the context's state undefined
// after that error; carrying on relies on the driver rejecting the one call and
// nothing else, as Mesa does.
unsigned MapRenderer::begin_colour_texture(const MapExtent& extent) {
    if (extent.nx == 0 || !can_draw_into(extent.nx, extent.ny)) {
        return 0;
    }
    GLuint colour = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &colour);
    glTextureStorage2D(colour, mip_levels(extent.nx, extent.ny), GL_RGBA8, extent.nx, extent.ny);
    if (!keep_without_error(colour)) {
        return 0;
    }
    // Averaging is done on these display values, not on linear light, which
    // darkens strong contrasts a little. Good enough for a preview.
    glTextureParameteri(colour, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(colour, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // The default wraps around, which would blend opposite edges of the map.
    glTextureParameteri(colour, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(colour, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return colour;
}

bool MapRenderer::draw_colour_rows(const Source& source, int first, int count) const {
    // Level 0 is the shader's own output, one pixel per cell. Framebuffer row 0
    // is texture row 0, so cell (i, j) lands in texel (i, j).
    GLuint framebuffer = 0;
    glCreateFramebuffers(1, &framebuffer);
    glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT0, source.colour, 0);
    const bool complete = glCheckNamedFramebufferStatus(framebuffer, GL_FRAMEBUFFER) ==
                          GL_FRAMEBUFFER_COMPLETE;
    if (complete) {
        const ViewportPx cells{source.extent.nx, source.extent.ny};
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        draw_pass(source, false, wanted_, fit_view(source.extent, cells), cells, 0.0f, 0.0f,
                  0.0f, PixelRows{first, count});
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    glDeleteFramebuffers(1, &framebuffer);
    return keep_without_error(source.colour, complete);
}

bool MapRenderer::finish_colour_texture(unsigned colour) {
    glGenerateTextureMipmap(colour);
    return keep_without_error(colour);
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
    if (shown_.elevation == 0) {
        return;
    }
    // More than one cell per pixel: average, to avoid shimmer, if there is a
    // colour texture to average from.
    const bool average = shown_.colour != 0 && view.metres_per_pixel > shown_.extent.dx;
    draw_pass(shown_, average, wanted_, view, viewport, background_r, background_g,
              background_b);
}

void MapRenderer::draw_pass(const Source& source, bool use_colour_texture, Layers layers,
                            const View2D& view, ViewportPx viewport, float background_r,
                            float background_g, float background_b,
                            std::optional<PixelRows> rows) const {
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
    if (rows) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, rows->first, viewport.width, rows->count);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    glDisable(GL_CULL_FACE);
    glDisable(GL_DITHER);  // the bytes should be the nearest to the shader's output
    glUseProgram(program);
    glBindVertexArray(vao_);
    glBindTextureUnit(0, source.elevation);
    // Unbound unless read: while the map is coloured, this texture is being
    // drawn into.
    glBindTextureUnit(1, use_colour_texture ? source.colour : 0);
    glBindTextureUnit(2, source.water);
    glBindTextureUnit(3, source.area);
    glBindTextureUnit(4, ground_texture(source, layers.ground));
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(0);
    glUseProgram(0);
}

std::vector<std::uint8_t> MapRenderer::render_one_pixel_per_cell(Layers layers) const {
    if (shown_.elevation == 0) {
        throw std::runtime_error("MapRenderer: no map uploaded");
    }
    const int nx = shown_.extent.nx;
    const int ny = shown_.extent.ny;
    const ViewportPx viewport{nx, ny};
    const std::size_t row_bytes = 3 * static_cast<std::size_t>(nx);
    // The background is magenta, which no map colour is: a stray one shows.
    std::vector<std::uint8_t> pixels =
        draw_offscreen(nx, ny, false, [&] {
            draw_pass(shown_, false, layers, fit_view(shown_.extent, viewport), viewport, 1.0f,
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
