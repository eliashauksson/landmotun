// The 2D map: elevation coloured by height and hillshaded, drawn by
// shaders/map.frag. It matches the CPU preview colour.png (io/preview.hpp)
// cell for cell.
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
    // map. The copy is for display only; nothing reads it back into the
    // simulation. Throws std::invalid_argument for an empty field or a value
    // that is not finite as a float, and std::runtime_error if the map is too
    // large for the GPU. After a throw the earlier map is still there.
    void upload(const Field2D<double>& z);

    // The uploaded map's grid and elevation range. All zero before upload().
    const MapExtent& extent() const { return extent_; }
    double min_elevation_m() const { return z_min_; }
    double max_elevation_m() const { return z_max_; }

    // Draws the map over the whole viewport of the current framebuffer, with
    // background (RGB, each in [0, 1]) outside the map. Draws nothing before
    // upload().
    void draw(const View2D& view, ViewportPx viewport, float background_r, float background_g,
              float background_b) const;

    // For checking the shader: draws into an offscreen RGBA8 buffer with one
    // pixel per cell and returns RGB bytes, north-up, laid out like
    // colour_pixels(). Binds the default framebuffer afterwards. Throws
    // std::runtime_error before upload() or if the buffer cannot be made.
    std::vector<std::uint8_t> render_one_pixel_per_cell() const;

private:
    ShaderProgram program_;
    unsigned vao_ = 0;      // empty: the vertex shader needs no vertex data
    unsigned texture_ = 0;  // R32F, texel (i, j) = cell (i, j)
    MapExtent extent_;
    double z_min_ = 0.0;
    double z_max_ = 0.0;
};

}  // namespace lm
