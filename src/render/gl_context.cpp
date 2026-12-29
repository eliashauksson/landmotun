#include "render/gl_context.hpp"

#include <glad/gl.h>

#include <cstddef>
#include <cstdio>
#include <stdexcept>

namespace lm {
namespace {

std::string gl_string(GLenum name) {
    const GLubyte* text = glGetString(name);
    return text != nullptr ? std::string(reinterpret_cast<const char*>(text))
                           : std::string("(unknown)");
}

const char* source_name(GLenum source) {
    switch (source) {
        case GL_DEBUG_SOURCE_API: return "api";
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM: return "window system";
        case GL_DEBUG_SOURCE_SHADER_COMPILER: return "shader compiler";
        case GL_DEBUG_SOURCE_THIRD_PARTY: return "third party";
        case GL_DEBUG_SOURCE_APPLICATION: return "application";
        default: return "other";
    }
}

const char* type_name(GLenum type) {
    switch (type) {
        case GL_DEBUG_TYPE_ERROR: return "error";
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "deprecated";
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: return "undefined behaviour";
        case GL_DEBUG_TYPE_PORTABILITY: return "portability";
        case GL_DEBUG_TYPE_PERFORMANCE: return "performance";
        case GL_DEBUG_TYPE_MARKER: return "marker";
        default: return "other";
    }
}

const char* severity_name(GLenum severity) {
    switch (severity) {
        case GL_DEBUG_SEVERITY_HIGH: return "high";
        case GL_DEBUG_SEVERITY_MEDIUM: return "medium";
        case GL_DEBUG_SEVERITY_LOW: return "low";
        default: return "notification";
    }
}

void GLAD_API_PTR debug_callback(GLenum source, GLenum type, GLuint id, GLenum severity,
                                 GLsizei /*length*/, const GLchar* message,
                                 const void* /*user*/) {
    std::fprintf(stderr, "GL debug [%s, %s, %s, id %u]: %s\n", severity_name(severity),
                 source_name(source), type_name(type), id, message);
}

// Gives framebuffer new storage of this size and samples a pixel: RGBA8 in renderbuffers[0] and, if
// asked, a float depth buffer in renderbuffers[1]. The names must exist. what
// begins the message of the std::runtime_error thrown if that fails.
void attach_buffers(GLuint framebuffer, const GLuint (&renderbuffers)[2], int width_px,
                    int height_px, bool with_depth, int samples, const char* what) {
    GLint limit = 0;
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &limit);
    if (width_px <= 0 || height_px <= 0 || width_px > limit || height_px > limit) {
        throw std::runtime_error(std::string(what) + ": no offscreen buffer can have this size");
    }
    const int several = samples > 1 ? samples : 0;  // 0 is a buffer without any
    glNamedRenderbufferStorageMultisample(renderbuffers[0], several, GL_RGBA8, width_px, height_px);
    glNamedFramebufferRenderbuffer(framebuffer, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                   renderbuffers[0]);
    if (with_depth) {
        glNamedRenderbufferStorageMultisample(renderbuffers[1], several, GL_DEPTH_COMPONENT32F,
                                              width_px, height_px);
        glNamedFramebufferRenderbuffer(framebuffer, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                       renderbuffers[1]);
    }
    if (glCheckNamedFramebufferStatus(framebuffer, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error(std::string(what) + ": the framebuffer is incomplete");
    }
}

}  // namespace

bool load_gl(GlLoadFunc load) {
    const int version = gladLoadGL(load);
    if (version == 0) {
        return false;
    }
    return GLAD_VERSION_MAJOR(version) > 4 ||
           (GLAD_VERSION_MAJOR(version) == 4 && GLAD_VERSION_MINOR(version) >= 6);
}

GlInfo query_gl_info() {
    GlInfo info;
    info.vendor = gl_string(GL_VENDOR);
    info.renderer = gl_string(GL_RENDERER);
    info.version = gl_string(GL_VERSION);
    info.glsl_version = gl_string(GL_SHADING_LANGUAGE_VERSION);
    GLint flags = 0;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    info.debug_context = (static_cast<GLuint>(flags) & GL_CONTEXT_FLAG_DEBUG_BIT) != 0;
    return info;
}

bool is_software_renderer(std::string_view renderer) {
    for (const std::string_view name : {"llvmpipe", "softpipe", "SWR"}) {
        if (renderer.find(name) != std::string_view::npos) {
            return true;
        }
    }
    return false;
}

void install_debug_callback() {
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(debug_callback, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0,
                          nullptr, GL_FALSE);
}

void clear_framebuffer(int width_px, int height_px, float r, float g, float b) {
    glViewport(0, 0, width_px, height_px);
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void begin_reversed_depth() {
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GREATER);
}

void end_reversed_depth() {
    glDisable(GL_DEPTH_TEST);
    glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
    glDepthFunc(GL_LESS);
}

void clear_reversed_depth() {
    const float infinitely_far = 0.0f;
    glClearBufferfv(GL_DEPTH, 0, &infinitely_far);
}

void clear_gl_errors() {
    while (glGetError() != GL_NO_ERROR) {
    }
}

void finish_drawing() { glFinish(); }

std::vector<std::uint8_t> read_framebuffer_rgb(int width_px, int height_px) {
    std::vector<std::uint8_t> pixels(3 * static_cast<std::size_t>(width_px) *
                                     static_cast<std::size_t>(height_px));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    // Rows follow each other with no padding.
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, width_px, height_px, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
}

OffscreenImage draw_offscreen(int width_px, int height_px, bool with_depth,
                              const std::function<void()>& draw) {
    struct Buffers {
        GLuint renderbuffers[2] = {};  // colour, depth
        GLuint framebuffer = 0;
        Buffers() {
            glCreateRenderbuffers(2, renderbuffers);
            glCreateFramebuffers(1, &framebuffer);
        }
        ~Buffers() {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &framebuffer);
            glDeleteRenderbuffers(2, renderbuffers);
        }
    } buffers;
    attach_buffers(buffers.framebuffer, buffers.renderbuffers, width_px, height_px, with_depth,
                   1, "draw_offscreen");
    const std::size_t pixels =
        static_cast<std::size_t>(width_px) * static_cast<std::size_t>(height_px);
    OffscreenImage image{std::vector<std::uint8_t>(3 * pixels),
                         std::vector<float>(with_depth ? pixels : 0)};
    glBindFramebuffer(GL_FRAMEBUFFER, buffers.framebuffer);
    draw();
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, width_px, height_px, GL_RGB, GL_UNSIGNED_BYTE, image.rgb.data());
    if (with_depth) {
        glReadPixels(0, 0, width_px, height_px, GL_DEPTH_COMPONENT, GL_FLOAT, image.depth.data());
    }
    return image;
}

SceneTarget::SceneTarget() {
    glCreateRenderbuffers(2, renderbuffers_);
    glCreateFramebuffers(1, &framebuffer_);
}

SceneTarget::~SceneTarget() {
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteRenderbuffers(2, renderbuffers_);
}

void SceneTarget::bind(ViewportPx size) {
    if (size_.width == 0 || size.width != size_.width || size.height != size_.height) {
        size_ = {};  // until it has worked, so that a failure is tried again
        attach_buffers(framebuffer_, renderbuffers_, size.width, size.height, true,
                       1, "SceneTarget");
        size_ = size;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
}

void SceneTarget::copy_to_window() const {
    glBlitNamedFramebuffer(framebuffer_, 0, 0, 0, size_.width, size_.height, 0, 0, size_.width,
                           size_.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

SmoothEdges::SmoothEdges() {
    glCreateRenderbuffers(2, renderbuffers_);
    glCreateFramebuffers(1, &framebuffer_);
}

SmoothEdges::~SmoothEdges() {
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteRenderbuffers(2, renderbuffers_);
}

void SmoothEdges::draw(ViewportPx picture, const PixelBox& box,
                       const std::function<void()>& draw) {
    if (box.left >= box.right || box.bottom >= box.top) {
        return;
    }
    if (picture != size_) {
        size_ = {};  // until it has worked, so that a failure is tried again
        // OpenGL 4.6 has four samples everywhere.
        attach_buffers(framebuffer_, renderbuffers_, picture.width, picture.height, true, 4,
                       "SmoothEdges");
        size_ = picture;
    }
    GLint bound = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
    const auto target = static_cast<GLuint>(bound);
    const auto copy = [&box](GLuint from, GLuint to, GLbitfield what) {
        glBlitNamedFramebuffer(from, to, box.left, box.bottom, box.right, box.top, box.left,
                               box.bottom, box.right, box.top, what, GL_NEAREST);
    };
    copy(target, framebuffer_, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    draw();
    copy(framebuffer_, target, GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
}

}  // namespace lm
