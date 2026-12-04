// landmotun: the sandbox app. It shows a map in 2D, with pan and zoom, or in 3D
// with an orbit camera, and has a panel (controls.hpp) to step it through time,
// generate, probe, save, load, export and take screenshots of it. The stepping
// runs on a worker thread (session/sim_thread.hpp).
// Start-up follows ImGui's example_sdl3_opengl3.

#include "controls.hpp"
#include "core/field2d.hpp"
#include "core/version.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "io/config.hpp"
#include "io/preview.hpp"
#include "render/gl_context.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "run_controls.hpp"
#include "session/map_data.hpp"
#include "sim/hillshade.hpp"
#include "sim/world.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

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
    "usage: landmotun [--config <file>] [--play] [--check-shading]\n"
    "                 [--allow-software-renderer] [--help]\n"
    "  --config <file>            terrain config to show\n"
    "                             (default: the project's configs/default.toml)\n"
    "  --play                     start stepping the map at once\n"
    "  --check-shading            compare the map shader with the CPU preview, print\n"
    "                             the difference and exit (status 1 if they differ)\n"
    "  --allow-software-renderer  run even if OpenGL is drawn on the CPU\n"
    "V switches between 2D and 3D; Home fits the map to the window\n"
    "F12 saves a screenshot of the map or 3D view, without the panel\n"
    "F1 opens and closes the settings help\n"
    "2D: drag to pan, wheel to zoom, hover to probe\n"
    "3D: drag to orbit, right-drag to pan, wheel to zoom\n";

struct Options {
    std::filesystem::path config = LM_SOURCE_DIR "/configs/default.toml";
    bool play = false;
    bool check_shading = false;
    bool allow_software_renderer = false;
};

constexpr float background_r = 0.10f;
constexpr float background_g = 0.12f;
constexpr float background_b = 0.15f;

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

// Renders the map with one pixel per cell and compares it with colour.png's
// pixels. The shader works in float and the CPU in double, so a channel may
// round to the neighbouring byte; anything more is a real difference.
int check_shading(const lm::MapRenderer& map, const lm::Field2D<double>& z) {
    const std::vector<std::uint8_t> cpu = lm::colour_pixels(z, lm::hillshade(z));
    const std::vector<std::uint8_t> gpu = map.render_one_pixel_per_cell();
    if (cpu.size() != gpu.size()) {
        std::fprintf(stderr, "landmotun: shading check: image sizes differ\n");
        return 1;
    }
    int largest = 0;
    std::size_t differing = 0;
    std::size_t too_different = 0;
    for (std::size_t pixel = 0; pixel < cpu.size() / 3; ++pixel) {
        int worst = 0;
        for (std::size_t c = 3 * pixel; c < 3 * pixel + 3; ++c) {
            worst = std::max(worst, std::abs(int{cpu[c]} - int{gpu[c]}));
        }
        largest = std::max(largest, worst);
        differing += worst > 0 ? 1u : 0u;
        too_different += worst > 1 ? 1u : 0u;
    }
    const bool passed = largest <= 1;
    std::printf("shading check, %d x %d cells, shader against CPU (bytes, 0..255):\n", z.nx(),
                z.ny());
    std::printf("  largest channel difference: %d\n", largest);
    std::printf("  pixels differing at all:    %zu of %zu\n", differing, cpu.size() / 3);
    std::printf("  pixels differing by > 1:    %zu\n", too_different);
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed ? 0 : 1;
}

// The mouse position in View2D's framebuffer pixels (y up), or nothing while
// the mouse is outside the window. ImGui reports it in window units with y
// down; the two units differ on a scaled display, by pixels_per_unit.
struct PixelPoint {
    double x = 0.0;
    double y = 0.0;
};

std::optional<PixelPoint> mouse_pixel(lm::ViewportPx viewport, double pixels_per_unit_x,
                                      double pixels_per_unit_y) {
    if (!ImGui::IsMousePosValid()) {
        return std::nullopt;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    return PixelPoint{static_cast<double>(mouse.x) * pixels_per_unit_x,
                      static_cast<double>(viewport.height) -
                          static_cast<double>(mouse.y) * pixels_per_unit_y};
}

// Mouse and keyboard on the 2D map.
void handle_map_input(lm::View2D& view, const lm::MapExtent& extent, lm::ViewportPx viewport,
                      double pixels_per_unit_x, double pixels_per_unit_y, bool& dragging) {
    const ImGuiIO& io = ImGui::GetIO();
    // WantCaptureMouse: the mouse belongs to a panel. A drag that began on the
    // map carries on wherever the mouse goes.
    const bool pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (pressed && !io.WantCaptureMouse) {
        dragging = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        dragging = false;
    }
    // Not on the first frame: that movement came before the button went down.
    if (dragging && !pressed) {
        lm::pan_by_pixels(view, static_cast<double>(io.MouseDelta.x) * pixels_per_unit_x,
                          -static_cast<double>(io.MouseDelta.y) * pixels_per_unit_y);
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f) {
        if (const auto mouse = mouse_pixel(viewport, pixels_per_unit_x, pixels_per_unit_y)) {
            // Each wheel step is the same ratio; a touchpad sends fractions.
            lm::zoom_about(view, extent, viewport, mouse->x, mouse->y,
                           std::pow(1.1, static_cast<double>(io.MouseWheel)));
        }
    }
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        view = lm::fit_view(extent, viewport);
    }
}

// Which 3D drags are going on.
struct OrbitDrags {
    bool orbit = false;  // left button
    bool pan = false;    // right button
};

// Whether a drag with button is going on. As in 2D: it starts on the map, not on
// a panel, and then carries on wherever the mouse goes. Also false on the first
// frame, whose movement came before the button went down.
bool update_drag(bool& dragging, ImGuiMouseButton button) {
    const bool pressed = ImGui::IsMouseClicked(button);
    if (pressed && !ImGui::GetIO().WantCaptureMouse) {
        dragging = true;
    }
    if (!ImGui::IsMouseDown(button)) {
        dragging = false;
    }
    return dragging && !pressed;
}

// Mouse and keyboard on the 3D view.
void handle_orbit_input(ViewState& views, const lm::Field2D<double>& surface,
                        const lm::MapRenderer& map, lm::ViewportPx viewport,
                        double pixels_per_unit_x, double pixels_per_unit_y, OrbitDrags& drags) {
    const ImGuiIO& io = ImGui::GetIO();
    // In framebuffer pixels, y up.
    const double dx = static_cast<double>(io.MouseDelta.x) * pixels_per_unit_x;
    const double dy = -static_cast<double>(io.MouseDelta.y) * pixels_per_unit_y;
    if (update_drag(drags.orbit, ImGuiMouseButton_Left)) {
        lm::orbit_by_pixels(views.camera, viewport, dx, dy);
    }
    if (update_drag(drags.pan, ImGuiMouseButton_Right)) {
        const auto before = views.camera.target;
        lm::pan_orbit(views.camera, map.extent(), viewport, dx, dy);
        // Not for a button held still or pushing against the map's edge, where
        // the target would follow a run.
        if (views.camera.target != before) {
            seat_target(views, surface, map.extent());
        }
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f) {
        const double aspect = static_cast<double>(viewport.width) / viewport.height;
        const lm::OrbitLimits limits = lm::orbit_limits(
            map.extent(),
            lm::shown_heights({map.min_elevation_m(), map.max_elevation_m()}, views.exaggeration),
            aspect);
        lm::zoom_orbit(views.camera, limits,
                       std::pow(1.1, static_cast<double>(io.MouseWheel)));
    }
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        fit_camera(views, surface, map, viewport);
    }
}

// Readies the camera for a frame: fits it if it does not yet show this grid, and
// draws its target's height (views.target_level_m) with the exaggeration.
// surface is the filled height.
void update_camera(ViewState& views, const lm::Field2D<double>& surface,
                   const lm::MapRenderer& map, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, surface, map, viewport);
    }
    views.camera.target.z = lm::shown_height(views.target_level_m, views.exaggeration);
}

// Says on screen that the 3D heights are not to scale, in the lower right
// corner.
void exaggeration_notice(const ViewState& views) {
    if (views.mode != ViewMode::terrain_3d || views.exaggeration == 1.0) {
        return;
    }
    char text[64];
    std::snprintf(text, sizeof text, "vertical exaggeration %.1fx", views.exaggeration);
    corner_notice(text, false);
}

bool same_grid(const lm::MapExtent& a, const lm::MapExtent& b) {
    return a.nx == b.nx && a.ny == b.ny && a.dx == b.dx && a.origin_x == b.origin_x &&
           a.origin_y == b.origin_y;
}

int run(const Options& options) {
    // The map comes first, so a bad config is reported without opening a window.
    // Any failure up to the first upload ends the program.
    ControlsState controls;
    controls.settings = lm::load_config(options.config);
    controls.map = lm::generate_map(controls.settings);
    controls.snapshot_path = LM_SOURCE_DIR "/out/world.lmsnap";
    controls.export_dir = LM_SOURCE_DIR "/out/export";
    controls.screenshot_dir = LM_SOURCE_DIR "/out/screenshots";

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
    SDL_WindowFlags window_flags =
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (options.check_shading) {
        window_flags |= SDL_WINDOW_HIDDEN;  // it draws offscreen
    }
    const std::unique_ptr<SDL_Window, WindowDeleter> window(SDL_CreateWindow(
        "landmotun", static_cast<int>(1280.0f * scale), static_cast<int>(800.0f * scale),
        window_flags));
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
    std::printf("depth bits:    %d\n", info.depth_bits);
    std::fflush(stdout);

    if (lm::is_software_renderer(info.renderer)) {
        if (!options.allow_software_renderer) {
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

    // Declared after the context, so they are destroyed while the context exists.
    lm::MapRenderer map(LM_SHADER_DIR);
    const lm::TerrainRenderer terrain(LM_SHADER_DIR);
    map.upload(controls.map.elevation, controls.map.fill, controls.map.drainage.area_m2,
               controls.map.receiver);
    if (options.check_shading) {
        return check_shading(map, controls.map.elevation);
    }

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

    // Wait for the window system to settle the size before the first fit.
    SDL_SyncWindow(window.get());

    controls.sim.adopt(controls.map.world);
    if (options.play) {
        start_run(controls);
    }

    ViewState views;
    views.has_depth = info.depth_bits > 0;
    bool view_fitted = false;
    bool dragging = false;
    OrbitDrags orbit_drags;
    while (process_events(window.get())) {
        // Vsync may not block for a minimised window, so don't spin.
        if ((SDL_GetWindowFlags(window.get()) & SDL_WINDOW_MINIMIZED) != 0) {
            SDL_Delay(10);
            continue;
        }

        // Read every frame: a resize or a move to another display changes them.
        lm::ViewportPx viewport;
        int window_width = 0;
        int window_height = 0;
        if (!SDL_GetWindowSizeInPixels(window.get(), &viewport.width, &viewport.height) ||
            !SDL_GetWindowSize(window.get(), &window_width, &window_height)) {
            return sdl_failure("SDL_GetWindowSize");
        }
        if (viewport.width <= 0 || viewport.height <= 0 || window_width <= 0 ||
            window_height <= 0) {
            SDL_Delay(10);
            continue;
        }
        // Once only: later resizes keep the centre and the scale.
        if (!view_fitted) {
            views.flat = lm::fit_view(map.extent(), viewport);
            view_fitted = true;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        // First, so that the whole frame sees one map.
        const lm::MapExtent shown = map.extent();
        if (apply_sim_update(controls, map)) {
            seat_target(views, controls.map.fill.filled, map.extent());
        }
        const double pixels_per_unit_x = static_cast<double>(viewport.width) / window_width;
        const double pixels_per_unit_y = static_cast<double>(viewport.height) / window_height;
        if (views.has_depth && !ImGui::GetIO().WantTextInput &&
            ImGui::IsKeyPressed(ImGuiKey_V, false)) {
            views.mode = views.mode == ViewMode::map_2d ? ViewMode::terrain_3d : ViewMode::map_2d;
            dragging = false;
            orbit_drags = {};
        }
        if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
            controls.screenshot_requested = true;
        }
        std::optional<lm::WorldPoint> pointer;
        if (views.mode == ViewMode::map_2d) {
            orbit_drags = {};
            handle_map_input(views.flat, map.extent(), viewport, pixels_per_unit_x,
                             pixels_per_unit_y, dragging);
            // After the input, so the probe uses the view this frame is drawn with.
            if (!ImGui::GetIO().WantCaptureMouse) {
                if (const auto mouse =
                        mouse_pixel(viewport, pixels_per_unit_x, pixels_per_unit_y)) {
                    pointer = lm::pixel_to_world(views.flat, viewport, mouse->x, mouse->y);
                }
            }
        } else {
            dragging = false;
            update_camera(views, controls.map.fill.filled, map, viewport);
            handle_orbit_input(views, controls.map.fill.filled, map, viewport, pixels_per_unit_x,
                               pixels_per_unit_y, orbit_drags);
        }
        controls_panel(controls, map, views, viewport, pointer);
        // A new grid is refitted. The same grid keeps the view, so that two
        // seeds can be compared in place.
        if (!same_grid(shown, map.extent())) {
            views.flat = lm::fit_view(map.extent(), viewport);
            views.camera_fitted = false;
        }
        update_camera(views, controls.map.fill.filled, map, viewport);
        exaggeration_notice(views);
        time_notice(controls);
        ImGui::Render();

        lm::clear_framebuffer(viewport.width, viewport.height, background_r, background_g,
                              background_b);
        if (views.mode == ViewMode::map_2d) {
            map.draw(views.flat, viewport, background_r, background_g, background_b);
        } else {
            terrain.draw(map, views.camera, viewport, views.exaggeration);
        }
        // Before ImGui draws: the picture has no panel.
        if (controls.screenshot_requested) {
            save_screenshot(controls, views, viewport);
        }
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (!SDL_GL_SwapWindow(window.get())) {
            return sdl_failure("SDL_GL_SwapWindow");
        }
    }
    print_picture_stats(controls.run.stats);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--allow-software-renderer") {
            options.allow_software_renderer = true;
        } else if (arg == "--play") {
            options.play = true;
        } else if (arg == "--check-shading") {
            options.check_shading = true;
        } else if (arg == "--config") {
            if (i + 1 == argc) {
                std::fprintf(stderr, "landmotun: --config needs a file\n%s", usage);
                return 2;
            }
            options.config = argv[++i];
        } else if (arg == "--help") {
            std::fputs(usage, stdout);
            return 0;
        } else {
            std::fprintf(stderr, "landmotun: unknown argument '%s'\n%s", argv[i], usage);
            return 2;
        }
    }
    try {
        return run(options);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "landmotun: %s\n", error.what());
        return 1;
    }
}
