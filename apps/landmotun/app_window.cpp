#include "app_window.hpp"

#include <cstdio>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include "core/version.hpp"

namespace {

bool set_gl_attributes() {
    int context_flags = 0;
#ifndef NDEBUG
    context_flags |= SDL_GL_CONTEXT_DEBUG_FLAG;
#endif
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, context_flags) &&
           SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) &&
           SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
}

}  // namespace

int sdl_failure(const char* what) {
    std::fprintf(stderr, "landmotun: %s failed: %s\n", what, SDL_GetError());
    return 1;
}

bool open_window(AppWindow& app, bool hidden) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        sdl_failure("SDL_Init");
        return false;
    }
    app.sdl.emplace();

    if (!set_gl_attributes()) {
        sdl_failure("SDL_GL_SetAttribute");
        return false;
    }

    app.scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (app.scale <= 0.0f) {
        app.scale = 1.0f;
    }
    SDL_WindowFlags window_flags =
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hidden) {
        window_flags |= SDL_WINDOW_HIDDEN;
    }
    app.window.reset(SDL_CreateWindow("landmotun", static_cast<int>(1280.0f * app.scale),
                                      static_cast<int>(800.0f * app.scale), window_flags));
    if (!app.window) {
        sdl_failure("SDL_CreateWindow");
        return false;
    }

    app.context.reset(SDL_GL_CreateContext(app.window.get()));
    if (!app.context) {
        sdl_failure("SDL_GL_CreateContext (OpenGL 4.6 core)");
        return false;
    }
    if (!SDL_GL_MakeCurrent(app.window.get(), app.context.get())) {
        sdl_failure("SDL_GL_MakeCurrent");
        return false;
    }
    if (!lm::load_gl(SDL_GL_GetProcAddress)) {
        std::fprintf(stderr, "landmotun: could not load OpenGL 4.6 functions\n");
        return false;
    }
    return true;
}

std::optional<lm::GlInfo> check_renderer(bool allow_software_renderer) {
    const char* video_driver = SDL_GetCurrentVideoDriver();
    const lm::GlInfo info = lm::query_gl_info();
    std::printf("%s\n", lm::version_string().c_str());
    std::printf("video driver:  %s\n", video_driver != nullptr ? video_driver : "(none)");
    std::printf("GL_VENDOR:     %s\n", info.vendor.c_str());
    std::printf("GL_RENDERER:   %s\n", info.renderer.c_str());
    std::printf("GL_VERSION:    %s\n", info.version.c_str());
    std::printf("GLSL version:  %s\n", info.glsl_version.c_str());
    std::printf("debug context: %s\n", info.debug_context ? "yes" : "no");
    std::printf("depth bits:    %d\n", info.depth_bits);
    std::fflush(stdout);

    if (lm::is_software_renderer(info.renderer)) {
        if (!allow_software_renderer) {
            std::fprintf(stderr,
                         "landmotun: OpenGL is running on the CPU (renderer \"%s\").\n"
                         "Check the graphics driver, or pass --allow-software-renderer "
                         "to run anyway.\n",
                         info.renderer.c_str());
            return std::nullopt;
        }
        std::fprintf(stderr, "landmotun: warning: using a software renderer\n");
    }

#ifndef NDEBUG
    lm::install_debug_callback();
#endif
    return info;
}

ImGuiContextGuard::ImGuiContextGuard() { ImGui::CreateContext(); }

ImGuiContextGuard::~ImGuiContextGuard() { ImGui::DestroyContext(); }

ImGuiSdlBackend::~ImGuiSdlBackend() { ImGui_ImplSDL3_Shutdown(); }

ImGuiGlBackend::~ImGuiGlBackend() { ImGui_ImplOpenGL3_Shutdown(); }

bool start_imgui(ImGuiSession& imgui, const AppWindow& app) {
    IMGUI_CHECKVERSION();
    imgui.context.emplace();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(app.scale);
    ImGui::GetStyle().FontScaleDpi = app.scale;

    if (!ImGui_ImplSDL3_InitForOpenGL(app.window.get(), app.context.get())) {
        std::fprintf(stderr, "landmotun: ImGui SDL3 backend failed to start\n");
        return false;
    }
    imgui.sdl.emplace();
    // Explicit, because ImGui's default on Linux (#version 130) is not
    // guaranteed to compile in a core profile.
    if (!ImGui_ImplOpenGL3_Init("#version 460 core")) {
        std::fprintf(stderr, "landmotun: ImGui OpenGL backend failed to start\n");
        return false;
    }
    imgui.gl.emplace();
    return true;
}
