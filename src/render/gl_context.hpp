// OpenGL start-up for an already current context.
//
// Boundary: lm_render knows OpenGL but not SDL, and its headers expose no GL
// types. Whoever owns the window creates the context, makes it current and
// calls load_gl() before anything else here.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core/view2d.hpp"

namespace lm {

using GlProc = void (*)();
// Looks up a GL function by name; SDL_GL_GetProcAddress has this signature.
using GlLoadFunc = GlProc (*)(const char* name);

// Loads the GL 4.6 core functions. Returns false if loading fails or the
// context is older than 4.6.
[[nodiscard]] bool load_gl(GlLoadFunc load);

struct GlInfo {
    std::string vendor;
    std::string renderer;
    std::string version;
    std::string glsl_version;
    bool debug_context = false;  // what the driver reports, not what was asked
};

[[nodiscard]] GlInfo query_gl_info();

// True if the GL_RENDERER string names a CPU rasteriser.
[[nodiscard]] bool is_software_renderer(std::string_view renderer);

// Prints GL debug messages to stderr, synchronously, so a breakpoint in the
// callback shows the offending call. Notification-severity messages are
// dropped. A driver may report little or nothing without a debug context.
void install_debug_callback();

// Sets the viewport to the whole framebuffer (size in pixels) and clears the
// colour.
void clear_framebuffer(int width_px, int height_px, float r, float g, float b);

// Depth as the 3D view has it, reversed (core/math.hpp, NDC): OpenGL's clip space and depth
// compare are set for it, and the depth test and writing are on. It clears nothing. After
// end_reversed_depth the depth test is off, and clip space and compare are OpenGL's own, which
// the 2D map and ImGui are drawn with.
void begin_reversed_depth();
void end_reversed_depth();
// Clears the depth to infinitely far. The depth mask must be on, as it is after
// begin_reversed_depth and at first.
void clear_reversed_depth();

// Clears the GL error flags, so that the next glGetError() is about what follows.
void clear_gl_errors();

// Waits until the GPU has carried out everything asked of it, to time it.
void finish_drawing();

// The window's back buffer, so call it after drawing and before the buffers are
// swapped. width_px * height_px * 3 bytes (RGB), the BOTTOM row first, as GL
// has it. The size is the framebuffer's. Both must be positive. Leaves the
// default framebuffer bound for reading.
[[nodiscard]] std::vector<std::uint8_t> read_framebuffer_rgb(int width_px, int height_px);

// What was drawn offscreen, both with the BOTTOM row first, as GL has them.
struct OffscreenImage {
    std::vector<std::uint8_t> rgb;  // 3 bytes a pixel
    // 1 a pixel; empty without a depth buffer. The 3D view (render/terrain_view.hpp)
    // leaves 0 where only sky was drawn, and more the nearer the ground is.
    std::vector<float> depth;
};

// Calls draw with a new framebuffer of this size bound (RGBA8 and, if asked, a
// float depth buffer; neither cleared), for the shading checks, and reads it
// back. draw must leave it bound. Binds the default framebuffer afterwards. Throws
// std::runtime_error if the buffer cannot be made; both sizes must be positive.
[[nodiscard]] OffscreenImage draw_offscreen(int width_px, int height_px, bool with_depth,
                                            const std::function<void()>& draw);

// A framebuffer for the 3D view: RGBA8 colour and a float depth buffer, which a
// window cannot have and reversed depth needs (core/math.hpp, NDC). Must be made
// and destroyed while its GL context is current.
class SceneTarget {
public:
    SceneTarget();
    ~SceneTarget();
    SceneTarget(const SceneTarget&) = delete;
    SceneTarget& operator=(const SceneTarget&) = delete;

    // Makes the next drawing go here. The buffers are made again, with undefined
    // contents, when the size differs from the last call's. Throws
    // std::runtime_error if they cannot be made or the size is not positive.
    void bind(ViewportPx size);
    // Copies the colour to the window's back buffer, whose size in pixels must be
    // bind's, and makes the next drawing go to the window.
    void copy_to_window() const;

private:
    unsigned renderbuffers_[2] = {};  // colour, depth
    unsigned framebuffer_ = 0;
    ViewportPx size_{};  // 0 x 0 until the buffers are made
};

// Smooth edges for one thing in the picture, with four samples a pixel in its own part of it, so
// that thin rods don't break up. With several samples for the whole 3D view a laptop's graphics
// chip took twice as long (docs/plans/s49f-results/). Must be made and destroyed while its GL
// context is current.
class SmoothEdges {
public:
    SmoothEdges();
    ~SmoothEdges();
    SmoothEdges(const SmoothEdges&) = delete;
    SmoothEdges& operator=(const SmoothEdges&) = delete;

    // Calls draw, which draws inside box over the bound framebuffer and against its depth, and
    // leaves the mean of the samples there. The framebuffer has one sample a pixel, the size
    // picture, RGBA8 colour and a float depth buffer, as SceneTarget's; its depth stays as it
    // was. Throws std::runtime_error as SceneTarget::bind.
    void draw(ViewportPx picture, const PixelBox& box, const std::function<void()>& draw);

private:
    unsigned renderbuffers_[2] = {};  // colour, depth
    unsigned framebuffer_ = 0;
    ViewportPx size_{};  // 0 x 0 until the buffers are made
};

}  // namespace lm
