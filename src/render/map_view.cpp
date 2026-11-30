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

}  // namespace

MapRenderer::MapRenderer(const std::filesystem::path& shader_dir)
    : program_(shader_dir / "map.vert", shader_dir / "map.frag") {
    glCreateVertexArrays(1, &vao_);
}

MapRenderer::~MapRenderer() {
    glDeleteTextures(1, &texture_);  // zero is ignored
    glDeleteVertexArrays(1, &vao_);
}

void MapRenderer::upload(const Field2D<double>& z) {
    if (z.empty()) {
        throw std::invalid_argument("MapRenderer: field is empty");
    }
    require_fits(z, GL_MAX_TEXTURE_SIZE, "a texture");

    // The range comes from the doubles, as in colour_pixels().
    double lo = z(0, 0);
    double hi = z(0, 0);
    std::vector<float> texels;
    texels.reserve(z.size());
    for (const double v : z.values()) {
        const float texel = static_cast<float>(v);
        if (!std::isfinite(texel)) {
            throw std::invalid_argument("MapRenderer: value is not finite as a float");
        }
        texels.push_back(texel);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }

    while (glGetError() != GL_NO_ERROR) {
    }
    GLuint texture = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    // One level only. The default minifying filter wants mipmaps, and a
    // texture without them would read as zero, so set both filters.
    glTextureStorage2D(texture, 1, GL_R32F, z.nx(), z.ny());
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // Rows are packed tightly. Field2D's row j = 0 (south) becomes texture
    // row 0, so texelFetch(ivec2(i, j)) reads cell (i, j).
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTextureSubImage2D(texture, 0, 0, 0, z.nx(), z.ny(), GL_RED, GL_FLOAT, texels.data());
    if (const GLenum error = glGetError(); error != GL_NO_ERROR) {
        glDeleteTextures(1, &texture);
        throw std::runtime_error("MapRenderer: could not create the texture (GL error " +
                                 std::to_string(error) + ")");
    }

    glDeleteTextures(1, &texture_);
    texture_ = texture;
    extent_ = {z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y()};
    z_min_ = lo;
    z_max_ = hi;
}

void MapRenderer::draw(const View2D& view, ViewportPx viewport, float background_r,
                       float background_g, float background_b) const {
    if (texture_ == 0) {
        return;
    }
    // The shader works in cell units: cell = floor(origin + pixel * step).
    // Doing the large subtraction here, in double, keeps the shader's floats
    // precise.
    const WorldPoint corner = pixel_to_world(view, viewport, 0.0, 0.0);
    const double cell_origin_x = (corner.x - extent_.origin_x) / extent_.dx;
    const double cell_origin_y = (corner.y - extent_.origin_y) / extent_.dx;
    const double cells_per_pixel = view.metres_per_pixel / extent_.dx;

    const SunDirection sun =
        sun_direction(hillshade_default_azimuth_deg, hillshade_default_altitude_deg);
    const double span = z_max_ - z_min_;

    const GLuint program = program_.id();
    const auto uniform = [program](const char* name) {
        return glGetUniformLocation(program, name);
    };
    glProgramUniform2f(program, uniform("u_cell_origin"), static_cast<float>(cell_origin_x),
                       static_cast<float>(cell_origin_y));
    glProgramUniform1f(program, uniform("u_cells_per_pixel"),
                       static_cast<float>(cells_per_pixel));
    glProgramUniform1f(program, uniform("u_dx"), static_cast<float>(extent_.dx));
    glProgramUniform1f(program, uniform("u_z_min"), static_cast<float>(z_min_));
    // Zero for a flat map, which then takes the lowest colour.
    glProgramUniform1f(program, uniform("u_inverse_z_span"),
                       span > 0.0 ? static_cast<float>(1.0 / span) : 0.0f);
    glProgramUniform3f(program, uniform("u_sun"), static_cast<float>(sun.east),
                       static_cast<float>(sun.north), static_cast<float>(sun.up));
    glProgramUniform3f(program, uniform("u_background"), background_r, background_g,
                       background_b);

    glViewport(0, 0, viewport.width, viewport.height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DITHER);  // the bytes should be the nearest to the shader's output
    glUseProgram(program);
    glBindVertexArray(vao_);
    glBindTextureUnit(0, texture_);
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
        draw(fit_view(extent_, viewport), viewport, 1.0f, 0.0f, 1.0f);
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
