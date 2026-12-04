// Starting up and shutting down SDL, the window, OpenGL and Dear ImGui. Start-up
// follows ImGui's example_sdl3_opengl3. Members of the structs here are declared
// in start-up order, so every way out shuts down in reverse order.
#pragma once

#include <memory>
#include <optional>

#include <SDL3/SDL.h>

#include "render/gl_context.hpp"

// Prints "<what> failed" with SDL's error and returns the app's exit status, 1.
int sdl_failure(const char* what);

struct SdlQuit {
    ~SdlQuit() { SDL_Quit(); }
};

struct WindowDeleter {
    void operator()(SDL_Window* window) const { SDL_DestroyWindow(window); }
};

struct GlContextDeleter {
    void operator()(SDL_GLContextState* context) const { SDL_GL_DestroyContext(context); }
};

struct AppWindow {
    std::optional<SdlQuit> sdl;  // set once SDL has started
    std::unique_ptr<SDL_Window, WindowDeleter> window;
    std::unique_ptr<SDL_GLContextState, GlContextDeleter> context;
    float scale = 1.0f;  // of the display's content
};

// Starts SDL, opens the window (hidden if asked) with an OpenGL 4.6 core context
// and loads OpenGL. Prints what failed and returns false.
bool open_window(AppWindow& app, bool hidden);

// Prints the program and OpenGL versions. Nothing, with a message, if OpenGL is
// drawn on the CPU and that is not allowed. Installs the debug callback in a
// debug build.
std::optional<lm::GlInfo> check_renderer(bool allow_software_renderer);

struct ImGuiContextGuard {
    ImGuiContextGuard();
    ~ImGuiContextGuard();
    ImGuiContextGuard(const ImGuiContextGuard&) = delete;
    ImGuiContextGuard& operator=(const ImGuiContextGuard&) = delete;
};

struct ImGuiSdlBackend {
    ~ImGuiSdlBackend();
};

struct ImGuiGlBackend {
    ~ImGuiGlBackend();
};

// Declare it after the AppWindow and the renderers.
struct ImGuiSession {
    std::optional<ImGuiContextGuard> context;
    std::optional<ImGuiSdlBackend> sdl;
    std::optional<ImGuiGlBackend> gl;
};

// Sets up Dear ImGui for the window. Prints what failed and returns false.
bool start_imgui(ImGuiSession& imgui, const AppWindow& app);
