// landmotun: the sandbox app. For now it opens an OpenGL 4.6 window and shows
// the Dear ImGui demo. Start-up follows ImGui's example_sdl3_opengl3.

#include "core/version.hpp"
#include "render/gl_context.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <cstdio>
#include <memory>
#include <string_view>

#ifdef LM_LSAN_SUPPRESSIONS
// Read by LeakSanitizer at start-up. Flags in the LSAN_OPTIONS environment
// variable take precedence one by one, so only LSAN_OPTIONS=suppressions=...
// replaces this file. The file is for system libraries only.
extern "C" const char* __lsan_default_options() {
    return "suppressions=" LM_LSAN_SUPPRESSIONS;
}
#endif

namespace {

constexpr const char* usage =
    "usage: landmotun [--allow-software-renderer] [--help]\n"
    "  --allow-software-renderer  run even if OpenGL is drawn on the CPU\n";

// The guards below are declared in start-up order inside run(), so every
// return path shuts down in reverse order.

struct SdlQuit {
    ~SdlQuit() { SDL_Quit(); }
};

struct WindowDeleter {
    void operator()(SDL_Window* window) const { SDL_DestroyWindow(window); }
};

struct GlContextDeleter {
    void operator()(SDL_GLContextState* context) const { SDL_GL_DestroyContext(context); }
};

struct ImGuiContextGuard {
    ImGuiContextGuard() { ImGui::CreateContext(); }
    ~ImGuiContextGuard() { ImGui::DestroyContext(); }
    ImGuiContextGuard(const ImGuiContextGuard&) = delete;
    ImGuiContextGuard& operator=(const ImGuiContextGuard&) = delete;
};

struct ImGuiSdlBackend {
    ~ImGuiSdlBackend() { ImGui_ImplSDL3_Shutdown(); }
};

struct ImGuiGlBackend {
    ~ImGuiGlBackend() { ImGui_ImplOpenGL3_Shutdown(); }
};

int sdl_failure(const char* what) {
    std::fprintf(stderr, "landmotun: %s failed: %s\n", what, SDL_GetError());
    return 1;
}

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

// Handles pending events. Returns false when the app should quit.
bool process_events(SDL_Window* window) {
    bool keep_running = true;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) {
            keep_running = false;
        }
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
            event.window.windowID == SDL_GetWindowID(window)) {
            keep_running = false;
        }
    }
    return keep_running;
}

int run(bool allow_software_renderer) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return sdl_failure("SDL_Init");
    }
    const SdlQuit sdl;

    if (!set_gl_attributes()) {
        return sdl_failure("SDL_GL_SetAttribute");
    }

    float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (scale <= 0.0f) {
        scale = 1.0f;
    }
    const std::unique_ptr<SDL_Window, WindowDeleter> window(SDL_CreateWindow(
        "landmotun", static_cast<int>(1280.0f * scale), static_cast<int>(800.0f * scale),
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if (!window) {
        return sdl_failure("SDL_CreateWindow");
    }

    const std::unique_ptr<SDL_GLContextState, GlContextDeleter> context(
        SDL_GL_CreateContext(window.get()));
    if (!context) {
        return sdl_failure("SDL_GL_CreateContext (OpenGL 4.6 core)");
    }
    if (!SDL_GL_MakeCurrent(window.get(), context.get())) {
        return sdl_failure("SDL_GL_MakeCurrent");
    }
    if (!lm::load_gl(SDL_GL_GetProcAddress)) {
        std::fprintf(stderr, "landmotun: could not load OpenGL 4.6 functions\n");
        return 1;
    }

    const char* video_driver = SDL_GetCurrentVideoDriver();
    const lm::GlInfo info = lm::query_gl_info();
    std::printf("%s\n", lm::version_string().c_str());
    std::printf("video driver:  %s\n", video_driver != nullptr ? video_driver : "(none)");
    std::printf("GL_VENDOR:     %s\n", info.vendor.c_str());
    std::printf("GL_RENDERER:   %s\n", info.renderer.c_str());
    std::printf("GL_VERSION:    %s\n", info.version.c_str());
    std::printf("GLSL version:  %s\n", info.glsl_version.c_str());
    std::printf("debug context: %s\n", info.debug_context ? "yes" : "no");
    std::fflush(stdout);

    if (lm::is_software_renderer(info.renderer)) {
        if (!allow_software_renderer) {
            std::fprintf(stderr,
                         "landmotun: OpenGL is running on the CPU (renderer \"%s\").\n"
                         "Check the graphics driver, or pass --allow-software-renderer "
                         "to run anyway.\n",
                         info.renderer.c_str());
            return 1;
        }
        std::fprintf(stderr, "landmotun: warning: using a software renderer\n");
    }

#ifndef NDEBUG
    lm::install_debug_callback();
#endif

    if (!SDL_GL_SetSwapInterval(1)) {
        std::fprintf(stderr, "landmotun: warning: no vsync: %s\n", SDL_GetError());
    }

    IMGUI_CHECKVERSION();
    const ImGuiContextGuard imgui;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui::GetStyle().FontScaleDpi = scale;

    if (!ImGui_ImplSDL3_InitForOpenGL(window.get(), context.get())) {
        std::fprintf(stderr, "landmotun: ImGui SDL3 backend failed to start\n");
        return 1;
    }
    const ImGuiSdlBackend imgui_sdl;
    // Explicit, because ImGui's default on Linux (#version 130) is not
    // guaranteed to compile in a core profile.
    if (!ImGui_ImplOpenGL3_Init("#version 460 core")) {
        std::fprintf(stderr, "landmotun: ImGui OpenGL backend failed to start\n");
        return 1;
    }
    const ImGuiGlBackend imgui_gl;

    bool show_demo = true;
    while (process_events(window.get())) {
        // Vsync may not block for a minimised window, so don't spin.
        if ((SDL_GetWindowFlags(window.get()) & SDL_WINDOW_MINIMIZED) != 0) {
            SDL_Delay(10);
            continue;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        if (show_demo) {
            ImGui::ShowDemoWindow(&show_demo);
        }
        ImGui::Render();

        int width_px = 0;
        int height_px = 0;
        if (!SDL_GetWindowSizeInPixels(window.get(), &width_px, &height_px)) {
            return sdl_failure("SDL_GetWindowSizeInPixels");
        }
        lm::clear_framebuffer(width_px, height_px, 0.10f, 0.12f, 0.15f);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (!SDL_GL_SwapWindow(window.get())) {
            return sdl_failure("SDL_GL_SwapWindow");
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    bool allow_software_renderer = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--allow-software-renderer") {
            allow_software_renderer = true;
        } else if (arg == "--help") {
            std::fputs(usage, stdout);
            return 0;
        } else {
            std::fprintf(stderr, "landmotun: unknown argument '%s'\n%s", argv[i], usage);
            return 2;
        }
    }
    return run(allow_software_renderer);
}
