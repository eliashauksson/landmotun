#include "render/map_view.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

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

void clear_gl_errors() {
    while (glGetError() != GL_NO_ERROR) {
    }
}

// The field as floats for the GPU, row j = 0 (south) first.
std::vector<float> float_texels(const Field2D<double>& field) {
    std::vector<float> texels;
    texels.reserve(field.size());
    for (const double v : field.values()) {
        const float texel = static_cast<float>(v);
        if (!std::isfinite(texel)) {
            throw std::invalid_argument("MapRenderer: value is not finite as a float");
        }
        texels.push_back(texel);
    }
    return texels;
}

// An R32F texture whose texel (i, j) is cell (i, j), or 0 if it cannot be made,
// with the GL error in error. Call with the GL error flags clear.
GLuint make_float_texture(int nx, int ny, const std::vector<float>& texels, GLenum& error) {
    GLuint texture = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    // One level only. The default minifying filter wants mipmaps, and a
    // texture without them would read as zero, so set both filters.
    glTextureStorage2D(texture, 1, GL_R32F, nx, ny);
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // Rows are packed tightly. Field2D's row j = 0 (south) becomes texture
    // row 0, so texelFetch(ivec2(i, j)) reads cell (i, j).
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTextureSubImage2D(texture, 0, 0, 0, nx, ny, GL_RED, GL_FLOAT, texels.data());
    error = glGetError();
    if (error != GL_NO_ERROR) {
        glDeleteTextures(1, &texture);
        clear_gl_errors();
        return 0;
    }
    return texture;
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

MapRenderer::MapRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "map.vert", shader_dir / "map.frag") {
    glCreateVertexArrays(1, &vao_);
}

MapRenderer::~MapRenderer() {
    glDeleteTextures(1, &texture_);  // zero is ignored
    glDeleteTextures(1, &colour_texture_);
    glDeleteTextures(1, &lake_texture_);
    glDeleteVertexArrays(1, &vao_);
}

void MapRenderer::upload(const Field2D<double>& z, const Field2D<double>& lake_depth) {
    if (z.empty()) {
        throw std::invalid_argument("MapRenderer: field is empty");
    }
    if (lake_depth.nx() != z.nx() || lake_depth.ny() != z.ny()) {
        throw std::invalid_argument("MapRenderer: the lake depth is on a different grid");
    }
    require_fits(z, GL_MAX_TEXTURE_SIZE, "a texture");

    std::vector<float> texels = float_texels(z);
    // The range comes from the doubles, as in colour_pixels().
    const auto [lo_at, hi_at] = std::minmax_element(z.values().begin(), z.values().end());
    const double lo = *lo_at;
    const double hi = *hi_at;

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

    // May be 0: the map is then shown without lakes.
    GLuint lakes = 0;
    try {
        lakes = make_float_texture(z.nx(), z.ny(), float_texels(lake_depth), error);
    } catch (...) {
        glDeleteTextures(1, &texture);
        throw;
    }

    Source next{texture, 0, lakes, {z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y()}, lo, hi};
    next.colour = make_colour_texture(next);

    glDeleteTextures(1, &texture_);
    glDeleteTextures(1, &colour_texture_);
    glDeleteTextures(1, &lake_texture_);
    texture_ = next.elevation;
    colour_texture_ = next.colour;
    lake_texture_ = next.lake_depth;
    extent_ = next.extent;
    z_min_ = next.z_min;
    z_max_ = next.z_max;
}

void MapRenderer::set_show_lakes(bool show) {
    if (show == show_lakes_) {
        return;
    }
    show_lakes_ = show;
    if (texture_ == 0 || lake_texture_ == 0) {
        return;  // nothing drawn depends on the setting
    }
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
        draw_pass(source, false, show_lakes_, fit_view(source.extent, cells), cells, 0.0f,
                  0.0f, 0.0f);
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
    return {texture_, colour_texture_, lake_texture_, extent_, z_min_, z_max_};
}

void MapRenderer::draw(const View2D& view, ViewportPx viewport, float background_r,
                       float background_g, float background_b) const {
    if (texture_ == 0) {
        return;
    }
    // More than one cell per pixel: average, to avoid shimmer, if there is a
    // colour texture to average from.
    const bool average = colour_texture_ != 0 && view.metres_per_pixel > extent_.dx;
    draw_pass(current(), average, show_lakes_, view, viewport, background_r, background_g,
              background_b);
}

void MapRenderer::draw_pass(const Source& source, bool use_colour_texture, bool show_lakes,
                            const View2D& view, ViewportPx viewport, float background_r,
                            float background_g, float background_b) const {
    // The shader works in cell units: cell = floor(origin + pixel * step).
    // Doing the large subtraction here, in double, keeps the shader's floats
    // precise.
    const WorldPoint corner = pixel_to_world(view, viewport, 0.0, 0.0);
    const MapExtent& extent = source.extent;
    const double cell_origin_x = (corner.x - extent.origin_x) / extent.dx;
    const double cell_origin_y = (corner.y - extent.origin_y) / extent.dx;
    const double cells_per_pixel = view.metres_per_pixel / extent.dx;

    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    const double span = source.z_max - source.z_min;

    const GLuint program = program_.id();
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    glProgramUniform2f(program, uniform("u_cell_origin"), static_cast<float>(cell_origin_x),
                       static_cast<float>(cell_origin_y));
    glProgramUniform1f(program, uniform("u_cells_per_pixel"),
                       static_cast<float>(cells_per_pixel));
    glProgramUniform1f(program, uniform("u_dx"), static_cast<float>(extent.dx));
    glProgramUniform1f(program, uniform("u_z_min"), static_cast<float>(source.z_min));
    // Zero for a flat map, which then takes the lowest colour.
    glProgramUniform1f(program, uniform("u_inverse_z_span"),
                       span > 0.0 ? static_cast<float>(1.0 / span) : 0.0f);
    glProgramUniform3f(program, uniform("u_sun"), static_cast<float>(sun.east),
                       static_cast<float>(sun.north), static_cast<float>(sun.up));
    glProgramUniform3f(program, uniform("u_background"), background_r, background_g,
                       background_b);
    glProgramUniform1i(program, uniform("u_use_colour_texture"), use_colour_texture ? 1 : 0);
    const bool draw_lakes = show_lakes && source.lake_depth != 0;
    glProgramUniform1i(program, uniform("u_show_lakes"), draw_lakes ? 1 : 0);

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
    glBindTextureUnit(2, draw_lakes ? source.lake_depth : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
}

std::vector<std::uint8_t> MapRenderer::render_one_pixel_per_cell() const {
    if (texture_ == 0) {
        throw std::runtime_error("MapRenderer: no map uploaded");
    }
    const int nx = extent_.nx;
    const int ny = extent_.ny;
    GLint limit = 0;
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &limit);
    if (nx > limit || ny > limit) {
        throw std::runtime_error("MapRenderer: the map is larger than an offscreen buffer can be");
    }
    // Allocated first, so that nothing below can throw while the buffers exist.
    const std::size_t row_bytes = 3 * static_cast<std::size_t>(nx);
    std::vector<std::uint8_t> pixels(row_bytes * static_cast<std::size_t>(ny));

    GLuint colour = 0;
    glCreateRenderbuffers(1, &colour);
    glNamedRenderbufferStorage(colour, GL_RGBA8, nx, ny);
    GLuint framebuffer = 0;
    glCreateFramebuffers(1, &framebuffer);
    glNamedFramebufferRenderbuffer(framebuffer, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
    const bool complete = glCheckNamedFramebufferStatus(framebuffer, GL_FRAMEBUFFER) ==
                          GL_FRAMEBUFFER_COMPLETE;
    if (complete) {
        const ViewportPx viewport{nx, ny};
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        // The background is magenta, which no map colour is: a stray one shows.
        // Without lakes: the CPU preview it is compared with has none.
        draw_pass(current(), false, false, fit_view(extent_, viewport), viewport, 1.0f, 0.0f,
                  1.0f);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glReadPixels(0, 0, nx, ny, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteRenderbuffers(1, &colour);
    if (!complete) {
        throw std::runtime_error("MapRenderer: the offscreen framebuffer is incomplete");
    }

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
