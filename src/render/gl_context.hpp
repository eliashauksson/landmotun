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
    // Bits per pixel of the window's depth buffer, as the driver reports them;
    // 0 if it has none. The 3D view needs one.
    int depth_bits = 0;
};

[[nodiscard]] GlInfo query_gl_info();

// True if the GL_RENDERER string names a CPU rasteriser.
[[nodiscard]] bool is_software_renderer(std::string_view renderer);

// Prints GL debug messages to stderr, synchronously, so a breakpoint in the
// callback shows the offending call. Notification-severity messages are
// dropped. A driver may report little or nothing without a debug context.
void install_debug_callback();

// Sets the viewport to the whole framebuffer (size in pixels) and clears the
// colour and depth buffers.
void clear_framebuffer(int width_px, int height_px, float r, float g, float b);

// The window's back buffer, so call it after drawing and before the buffers are
// swapped. width_px * height_px * 3 bytes (RGB), the BOTTOM row first, as GL
// has it. The size is the framebuffer's. Both must be positive. Leaves the
// default framebuffer bound for reading.
[[nodiscard]] std::vector<std::uint8_t> read_framebuffer_rgb(int width_px, int height_px);

// What was drawn offscreen, both with the BOTTOM row first, as GL has them.
struct OffscreenImage {
    std::vector<std::uint8_t> rgb;  // 3 bytes a pixel
    // 1 a pixel, as cleared where nothing was drawn; empty without a depth buffer.
    std::vector<float> depth;
};

// Calls draw with a new framebuffer of this size bound (RGBA8 and, if asked, a
// float depth buffer; neither cleared), for the shading checks, and reads it
// back. draw must leave it bound. Binds the default framebuffer afterwards. Throws
// std::runtime_error if the buffer cannot be made; both sizes must be positive.
[[nodiscard]] OffscreenImage draw_offscreen(int width_px, int height_px, bool with_depth,
                                            const std::function<void()>& draw);

}  // namespace lm
