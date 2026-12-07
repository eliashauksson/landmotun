// landmotun: the sandbox app. It shows a map in 2D, with pan and zoom, or in 3D
// with an orbit camera, and has a panel (controls.hpp) to step it through time,
// generate, probe, save, load, export and take screenshots of it. The stepping
// runs on a worker thread (session/sim_thread.hpp). Start-up is in
// app_window.hpp, keys and mouse in view_input.hpp.

#include "app_window.hpp"
#include "controls.hpp"
#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "io/config.hpp"
#include "io/preview.hpp"
#include "render/gl_context.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "run_controls.hpp"
#include "session/map_data.hpp"
#include "sim/hillshade.hpp"
#include "sim/world.hpp"
#include "smoke.hpp"
#include "view_input.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <string_view>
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
    "usage: landmotun [--config <file>] [--play] [--check-shading] [--smoke]\n"
    "                 [--allow-software-renderer] [--help]\n"
    "  --config <file>            terrain config to show\n"
    "                             (default: the project's configs/default.toml)\n"
    "  --play                     start stepping the map at once\n"
    "  --check-shading            compare the map shader with the CPU preview, print\n"
    "                             the difference and exit (status 1 if they differ)\n"
    "  --smoke                    run the app's main paths in its window, with keys and\n"
    "                             mouse pushed as events (files under out/smoke), print\n"
    "                             a line per check and exit (status 1 if one fails)\n"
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
    bool smoke = false;
    bool allow_software_renderer = false;
};

constexpr float background_r = 0.10f;
constexpr float background_g = 0.12f;
constexpr float background_b = 0.15f;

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

// The window's size, or nothing (with a message) if SDL cannot tell. The sizes
// are 0 where there is nothing to draw on.
std::optional<FrameSize> read_frame_size(SDL_Window* window) {
    FrameSize frame;
    int window_width = 0;
    int window_height = 0;
    if (!SDL_GetWindowSizeInPixels(window, &frame.viewport.width, &frame.viewport.height) ||
        !SDL_GetWindowSize(window, &window_width, &window_height)) {
        sdl_failure("SDL_GetWindowSize");
        return std::nullopt;
    }
    if (window_width <= 0 || window_height <= 0) {
        frame.viewport = {};
        return frame;
    }
    frame.pixels_per_unit_x = static_cast<double>(frame.viewport.width) / window_width;
    frame.pixels_per_unit_y = static_cast<double>(frame.viewport.height) / window_height;
    return frame;
}

// Takes the frame's input and the worker's pictures, and builds the panel and
// notices.
void build_ui(ControlsState& controls, lm::MapRenderer& map, ViewState& views, ViewDrags& drags,
              const FrameSize& frame) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    // First, so that the whole frame sees one map.
    const lm::MapExtent shown = map.extent();
    if (apply_sim_update(controls, map)) {
        seat_target(views, controls.map.water->fill.filled, map.extent());
    }
    handle_keys(controls, views, drags);
    const std::optional<lm::WorldPoint> pointer =
        handle_view_input(views, drags, controls.map.water->fill.filled, map, frame);
    controls_panel(controls, map, views, frame.viewport, pointer);
    // A new grid is refitted. The same grid keeps the view, so that two seeds
    // can be compared in place.
    if (!same_grid(shown, map.extent())) {
        views.flat = lm::fit_view(map.extent(), frame.viewport);
        views.camera_fitted = false;
    }
    update_camera(views, controls.map.water->fill.filled, map, frame.viewport);
    exaggeration_notice(views);
    time_notice(controls);
    ImGui::Render();
}

// Draws the view and the built UI into the back buffer, taking a screenshot that
// was asked for.
void draw_frame(ControlsState& controls, const lm::MapRenderer& map,
                const lm::TerrainRenderer& terrain, const ViewState& views,
                lm::ViewportPx viewport) {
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
}

// Frames until the window is closed. Returns the app's exit status.
// With smoke, its script is advanced after every frame and ends the loop.
int main_loop(SDL_Window* window, ControlsState& controls, lm::MapRenderer& map,
              const lm::TerrainRenderer& terrain, ViewState& views, Smoke* smoke) {
    bool view_fitted = false;
    ViewDrags drags;
    while (process_events(window)) {
        // Vsync may not block for a minimised window, so don't spin.
        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0) {
            SDL_Delay(10);
            continue;
        }

        // Read every frame: a resize or a move to another display changes it.
        const std::optional<FrameSize> frame = read_frame_size(window);
        if (!frame) {
            return 1;
        }
        if (frame->viewport.width <= 0 || frame->viewport.height <= 0) {
            SDL_Delay(10);
            continue;
        }
        // Once only: later resizes keep the centre and the scale.
        if (!view_fitted) {
            views.flat = lm::fit_view(map.extent(), frame->viewport);
            view_fitted = true;
        }

        build_ui(controls, map, views, drags, *frame);
        draw_frame(controls, map, terrain, views, frame->viewport);
        if (!SDL_GL_SwapWindow(window)) {
            return sdl_failure("SDL_GL_SwapWindow");
        }
        if (smoke != nullptr) {
            if (const std::optional<int> status =
                    smoke->after_frame({window, controls, views, map, *frame})) {
                return *status;
            }
        }
    }
    return 0;
}

// Where Save, Export and screenshots go, unless --smoke takes them elsewhere.
void use_default_paths(ControlsState& controls) {
    controls.snapshot_path = LM_SOURCE_DIR "/out/world.lmsnap";
    controls.export_dir = LM_SOURCE_DIR "/out/export";
    controls.screenshot_dir = LM_SOURCE_DIR "/out/screenshots";
}

int run(const Options& options) {
    // The map comes first, so a bad config is reported without opening a window.
    // Any failure up to the first upload ends the program.
    ControlsState controls;
    controls.settings = lm::load_config(options.config);
    controls.map = lm::generate_map(controls.settings);
    use_default_paths(controls);
    std::optional<Smoke> smoke;
    if (options.smoke) {
        smoke.emplace(LM_SOURCE_DIR "/out/smoke", controls);  // takes over the paths
    }

    AppWindow app;
    // --check-shading draws offscreen.
    if (!open_window(app, options.check_shading)) {
        return 1;
    }
    const std::optional<lm::GlInfo> info = check_renderer(options.allow_software_renderer);
    if (!info) {
        return 1;
    }

    // Declared after the window, so they are destroyed while the context exists.
    lm::MapRenderer map(LM_SHADER_DIR);
    const lm::TerrainRenderer terrain(LM_SHADER_DIR);
    map.upload(controls.map.elevation, controls.map.water->fill,
               controls.map.water->drainage.area_m2, controls.map.water->routing.receiver,
               controls.map.world.uplift_factor);
    if (options.check_shading) {
        return check_shading(map, controls.map.elevation);
    }

    if (!SDL_GL_SetSwapInterval(1)) {
        std::fprintf(stderr, "landmotun: warning: no vsync: %s\n", SDL_GetError());
    }
    ImGuiSession imgui;
    if (!start_imgui(imgui, app)) {
        return 1;
    }
    if (smoke) {
        ImGui::GetIO().IniFilename = nullptr;  // no saved layout in, none overwritten
    }

    // Wait for the window system to settle the size before the first fit.
    SDL_SyncWindow(app.window.get());

    controls.sim.adopt(controls.map.world);
    if (options.play) {
        start_run(controls);
    }

    ViewState views;
    views.has_depth = info->depth_bits > 0;
    const int status = main_loop(app.window.get(), controls, map, terrain, views,
                                 smoke ? &*smoke : nullptr);
    if (status == 0) {
        print_picture_stats(controls.run.stats);
    }
    return status;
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
        } else if (arg == "--smoke") {
            options.smoke = true;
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
    if (options.smoke && (options.play || options.check_shading)) {
        std::fprintf(stderr, "landmotun: --smoke cannot be combined with --play or "
                             "--check-shading\n%s", usage);
        return 2;
    }
    try {
        return run(options);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "landmotun: %s\n", error.what());
        return 1;
    }
}
