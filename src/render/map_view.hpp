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
// LAKES. Where the lake depth is above 0 and lakes are shown, the cell gets a
// flat water colour, darker the deeper, with no hillshade. This is drawn by the
// map shader only: the CPU previews have no lakes, and neither has the 3D view.
// The lake depth takes 4 more bytes per cell of GPU memory. If the GPU cannot
// hold it, the map is shown without lakes (has_lake_overlay).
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

    // Copies z and lake_depth (both metres, on the same grid) to the GPU as
    // 32-bit floats, replacing any earlier map, and tries to build the coloured
    // copy and its mipmaps (see above). These are for display only; nothing
    // reads them back into the simulation. Leaves the default framebuffer
    // bound. Throws std::invalid_argument for an empty field, grids of
    // different sizes or a value that is not finite as a float, and
    // std::runtime_error if the map is too large for the GPU. After a throw the
    // earlier map is still there. A lake texture that cannot be made is not an
    // error (see LAKES).
    void upload(const Field2D<double>& z, const Field2D<double>& lake_depth);

    // Whether the uploaded map's lakes can be drawn.
    bool has_lake_overlay() const { return lake_texture_ != 0; }

    // Whether draw() shows lakes; true at first, and kept across uploads. A
    // change rebuilds the coloured copy. If that fails, the map is drawn with
    // one cell per pixel at every zoom, so it never shows the old setting.
    // Leaves the default framebuffer bound.
    void set_show_lakes(bool show);
    bool show_lakes() const { return show_lakes_; }

    // The uploaded map's grid and elevation range. All zero before upload().
    const MapExtent& extent() const { return extent_; }
    double min_elevation_m() const { return z_min_; }
    double max_elevation_m() const { return z_max_; }

    // The GL name of the R32F elevation texture, texel (i, j) = cell (i, j),
    // for the 3D view (render/terrain_view.hpp). 0 before upload(). upload()
    // replaces it, so ask each time it is used and never keep the value.
    unsigned elevation_texture() const { return texture_; }

    // Draws the map over the whole viewport of the current framebuffer, with
    // background (RGB, each in [0, 1]) outside the map. Draws nothing before
    // upload().
    void draw(const View2D& view, ViewportPx viewport, float background_r, float background_g,
              float background_b) const;

    // For checking the shader: draws into an offscreen RGBA8 buffer with one
    // pixel per cell, always computing each cell's colour from the elevation
    // (never from the coloured copy) and never showing lakes, and returns RGB
    // bytes, north-up, laid out like colour_pixels(). Binds the default
    // framebuffer afterwards. Throws
    // std::runtime_error before upload() or if the buffer cannot be made.
    std::vector<std::uint8_t> render_one_pixel_per_cell() const;

private:
    // What a drawing pass reads. Passed explicitly so that upload() can colour
    // a new map before it replaces the old one.
    struct Source {
        unsigned elevation = 0;  // R32F, texel (i, j) = cell (i, j)
        unsigned colour = 0;     // RGBA8 with mipmaps, same layout; 0 if none
        unsigned lake_depth = 0;  // R32F, same layout; 0 if none
        MapExtent extent;
        double z_min = 0.0;
        double z_max = 0.0;
    };

    // Draws into the bound framebuffer. With use_colour_texture false the
    // shader computes each cell's colour and source.colour is not used; only
    // then does show_lakes matter, as the coloured copy has it built in.
    void draw_pass(const Source& source, bool use_colour_texture, bool show_lakes,
                   const View2D& view, ViewportPx viewport, float background_r,
                   float background_g, float background_b) const;

    Source current() const;

    // The coloured copy of source's map, with lakes if show_lakes_, or 0 if the
    // GPU cannot make it. source.colour is not used. Leaves the default
    // framebuffer bound.
    unsigned make_colour_texture(const Source& source) const;

    ShaderProgram program_;
    unsigned vao_ = 0;  // empty: the vertex shader needs no vertex data
    unsigned texture_ = 0;
    unsigned colour_texture_ = 0;  // 0 if the GPU could not make it
    unsigned lake_texture_ = 0;    // 0 if the GPU could not make it
    bool show_lakes_ = true;
    MapExtent extent_;
    double z_min_ = 0.0;
    double z_max_ = 0.0;
};

}  // namespace lm
