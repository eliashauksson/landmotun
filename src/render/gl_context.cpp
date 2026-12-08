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

// Of the default framebuffer.
int window_depth_bits() {
    GLint type = GL_NONE;
    glGetNamedFramebufferAttachmentParameteriv(
        0, GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if (type == GL_NONE) {
        return 0;  // asking for its size would be an error
    }
    GLint bits = 0;
    glGetNamedFramebufferAttachmentParameteriv(0, GL_DEPTH,
                                               GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE, &bits);
    return bits;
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
    info.depth_bits = window_depth_bits();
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
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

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
    GLint limit = 0;
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &limit);
    if (width_px <= 0 || height_px <= 0 || width_px > limit || height_px > limit) {
        throw std::runtime_error("draw_offscreen: no offscreen buffer can have this size");
    }
    // Allocated first, so that only draw can throw while the buffers exist.
    const std::size_t pixels =
        static_cast<std::size_t>(width_px) * static_cast<std::size_t>(height_px);
    OffscreenImage image{std::vector<std::uint8_t>(3 * pixels),
                         std::vector<float>(with_depth ? pixels : 0)};

    struct Buffers {
        GLuint renderbuffers[2] = {};  // colour, depth
        GLuint framebuffer = 0;
        ~Buffers() {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &framebuffer);
            glDeleteRenderbuffers(2, renderbuffers);
        }
    } buffers;
    glCreateRenderbuffers(2, buffers.renderbuffers);
    glNamedRenderbufferStorage(buffers.renderbuffers[0], GL_RGBA8, width_px, height_px);
    glCreateFramebuffers(1, &buffers.framebuffer);
    glNamedFramebufferRenderbuffer(buffers.framebuffer, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                   buffers.renderbuffers[0]);
    if (with_depth) {
        glNamedRenderbufferStorage(buffers.renderbuffers[1], GL_DEPTH_COMPONENT32F, width_px,
                                   height_px);
        glNamedFramebufferRenderbuffer(buffers.framebuffer, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                       buffers.renderbuffers[1]);
    }
    if (glCheckNamedFramebufferStatus(buffers.framebuffer, GL_FRAMEBUFFER) !=
        GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error("draw_offscreen: the framebuffer is incomplete");
    }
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

}  // namespace lm
