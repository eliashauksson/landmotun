// The plane in flight, drawn into the 3D view after the ground (render/terrain_view.hpp), which
// hides it where it is nearer. What it looks like is core/plane_shape.hpp's.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <filesystem>

#include "core/flight.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/shader.hpp"

namespace lm {

// Must be destroyed while its GL context is still current.
class PlaneRenderer {
public:
    // shader_dir holds the plane's shaders. Throws std::runtime_error.
    explicit PlaneRenderer(const std::filesystem::path& shader_dir);
    ~PlaneRenderer();
    PlaneRenderer(const PlaneRenderer&) = delete;
    PlaneRenderer& operator=(const PlaneRenderer&) = delete;

    // Draws over the framebuffer that TerrainRenderer::draw has just drawn into with the same
    // eye, viewport and exaggeration, and against its depth. In the sun of the ground, and in
    // the haze over the map's sea, which stands at sea_m.
    void draw(const Flight& flight, const EyeView& eye, ViewportPx viewport, double exaggeration,
              double sea_m);

private:
    ShaderProgram program_;
    unsigned vao_ = 0;
    unsigned vertex_buffer_ = 0;  // the corners of the frame
};

}  // namespace lm
