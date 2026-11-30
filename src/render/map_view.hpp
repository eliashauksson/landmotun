// The 2D map: elevation coloured by height and hillshaded, drawn by
// shaders/map.frag. At one cell per pixel or closer, each pixel shows its
// cell's colour, which matches the CPU preview colour.png (io/preview.hpp).
// Zoomed out further, each pixel shows an average of the nearby cells'
// colours, taken from downscaled copies of the coloured map (mipmaps). Without
// that, panning changes which single cell a pixel picks, and the map shimmers.
// The copies take about 5.3 bytes per cell of GPU memory. If the GPU cannot
// make them (16384 x 16384 on Intel Iris Xe), the map is still shown, with one
// cell per pixel at every zoom, and can shimmer.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "render/shader.hpp"

namespace lm {

// Must be destroyed while its GL context is still current.
class MapRenderer {
public:
    // shader_dir holds map.vert and map.frag. Throws std::runtime_error.
    explicit MapRenderer(const std::filesystem::path& shader_dir);
    ~MapRenderer();
    MapRenderer(const MapRenderer&) = delete;
    MapRenderer& operator=(const MapRenderer&) = delete;

    // Copies z (metres) to the GPU as 32-bit floats, replacing any earlier
    // map, and tries to build the coloured copy and its mipmaps (see above).
    // These are for display only; nothing reads them back into the simulation.
    // Leaves the default framebuffer bound. Throws
    // std::invalid_argument for an empty field or a value that is not finite as
    // a float, and std::runtime_error if the map is too large for the GPU.
    // After a throw the earlier map is still there.
    void upload(const Field2D<double>& z);

    // The uploaded map's grid and elevation range. All zero before upload().
    const MapExtent& extent() const { return extent_; }
    double min_elevation_m() const { return z_min_; }
    double max_elevation_m() const { return z_max_; }

    // The GL names of the textures, for the 3D view (render/terrain_view.hpp):
    // the R32F elevation, and the coloured copy with its mipmaps, both with
    // texel (i, j) = cell (i, j). 0 before upload(); the coloured copy is also 0
    // if the GPU could not make it. upload() replaces both, so ask each time
    // they are used and never keep the values.
    unsigned elevation_texture() const { return texture_; }
    unsigned colour_texture() const { return colour_texture_; }

    // Draws the map over the whole viewport of the current framebuffer, with
    // background (RGB, each in [0, 1]) outside the map. Draws nothing before
    // upload().
    void draw(const View2D& view, ViewportPx viewport, float background_r, float background_g,
              float background_b) const;

    // For checking the shader: draws into an offscreen RGBA8 buffer with one
    // pixel per cell, always computing each cell's colour from the elevation
    // (never from the coloured copy), and returns RGB bytes, north-up, laid
    // out like colour_pixels(). Binds the default framebuffer afterwards. Throws
    // std::runtime_error before upload() or if the buffer cannot be made.
    std::vector<std::uint8_t> render_one_pixel_per_cell() const;

private:
    // What a drawing pass reads. Passed explicitly so that upload() can colour
    // a new map before it replaces the old one.
    struct Source {
        unsigned elevation = 0;  // R32F, texel (i, j) = cell (i, j)
        unsigned colour = 0;     // RGBA8 with mipmaps, same layout; 0 if none
        MapExtent extent;
        double z_min = 0.0;
        double z_max = 0.0;
    };

    // Draws into the bound framebuffer. With use_colour_texture false the
    // shader computes each cell's colour and source.colour is not used.
    void draw_pass(const Source& source, bool use_colour_texture, const View2D& view,
                   ViewportPx viewport, float background_r, float background_g,
                   float background_b) const;

    Source current() const;

    // The coloured copy of source's map, or 0 if the GPU cannot make it.
    // source.colour is not used. Leaves the default framebuffer bound.
    unsigned make_colour_texture(const Source& source) const;

    ShaderProgram program_;
    unsigned vao_ = 0;  // empty: the vertex shader needs no vertex data
    unsigned texture_ = 0;
    unsigned colour_texture_ = 0;  // 0 if the GPU could not make it
    MapExtent extent_;
    double z_min_ = 0.0;
    double z_max_ = 0.0;
};

}  // namespace lm
