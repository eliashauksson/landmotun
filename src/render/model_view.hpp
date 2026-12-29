// A 3D model, such as the plane in flight, drawn into the 3D view after the ground
// (render/terrain_view.hpp), which hides it where it is nearer. How it is placed, lit and hazed
// is written in core/model.hpp.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "core/model.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/gl_context.hpp"
#include "render/shader.hpp"

namespace lm {

// Must be destroyed while its GL context is still current.
class ModelRenderer {
public:
    // shader_dir holds the models' shaders. Throws std::runtime_error.
    ModelRenderer(const std::filesystem::path& shader_dir, const Model& model);
    ~ModelRenderer();
    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    // Draws over the framebuffer that TerrainRenderer::draw has just drawn into with the same
    // eye, viewport and exaggeration, and against its depth. In the sun of the ground, and in
    // the haze over the map's sea, which stands at sea_m.
    void draw(const ModelPlace& place, const EyeView& eye, ViewportPx viewport,
              double exaggeration, double sea_m) const;
    // The same with smooth edges; leaves the depth as it was.
    void draw_smooth(SmoothEdges& edges, const ModelPlace& place, const EyeView& eye,
                     ViewportPx viewport, double exaggeration, double sea_m) const;

private:
    struct Part {
        std::optional<ModelAxis> turns;
        int first_index = 0;  // in index_buffer_
        int indices = 0;
    };
    ShaderProgram program_;
    std::vector<Part> parts_;
    double radius_m_ = 0.0;  // model_radius_m
    unsigned vao_ = 0;
    unsigned vertex_buffer_ = 0;
    unsigned index_buffer_ = 0;
};

}  // namespace lm
