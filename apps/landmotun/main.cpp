// landmotun: the sandbox app. It shows a map in 2D, with pan and zoom, or in 3D
// with an orbit camera or from a plane in flight (flight_view.hpp), and has a bar (bar.hpp)
// to step it through time, a button for what colours the ground with its legend
// (colours.hpp), panels (panels.hpp) to change how it does, a card pinned to the ground by a
// click (probe_card.hpp), the technical numbers (numbers.hpp), a page to make a new map
// (new_map_page.hpp), and one of the saved worlds, to save, open and export them
// (worlds_page.hpp). The stepping runs on a worker thread (session/sim_thread.hpp). Start-up is
// in app_window.hpp, keys and mouse in view_input.hpp.

#include "app_window.hpp"
#include "colours.hpp"
#include "controls.hpp"
#include "core/parallel.hpp"
#include "core/view2d.hpp"
#include "flight_view.hpp"
#include "frame_times.hpp"
#include "io/config.hpp"
#include "io/model_file.hpp"
#include "io/settings_help.hpp"
#include "look_panel.hpp"
#include "message_box.hpp"
#include "new_map_page.hpp"
#include "numbers.hpp"
#include "page.hpp"
#include "panels.hpp"
#include "pictures.hpp"
#include "plane_choice.hpp"
#include "plane_models.hpp"
#include "probe_card.hpp"
#include "replace_world.hpp"
#include "render/gl_context.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "run_controls.hpp"
#include "shading_check.hpp"
#include "session/map_data.hpp"
#include "sim/world.hpp"
#include "smoke.hpp"
#include "view_group.hpp"
#include "view_input.hpp"
#include "worlds_page.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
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

constexpr const char* options_usage =
    "usage: landmotun [--config <file>] [--play] [--check-shading] [--smoke]\n"
    "                 [--frame-times] [--allow-software-renderer] [--help]\n"
    "  --config <file>            map config to start from\n"
    "                             (default: the project's configs/default.toml)\n"
    "  --play                     start stepping the map at once\n"
    "  --check-shading            compare the map and 3D shaders with the same pictures\n"
    "                             made on the CPU, print the differences and exit\n"
    "                             (status 1 if they differ)\n"
    "  --smoke                    run the app's main paths in its window, with keys and\n"
    "                             mouse pushed as events (files under out/smoke), print\n"
    "                             a line per check and exit (status 1 if one fails)\n"
    "  --frame-times              draw the map in 3D from fixed cameras and in flight,\n"
    "                             print how long a frame takes and how fast the map\n"
    "                             plays, and exit\n"
    "  --allow-software-renderer  run even if OpenGL is drawn on the CPU\n"
    "Keys and mouse:\n";

std::string usage() { return options_usage + lm::key_help_text(); }

struct Options {
    std::filesystem::path config = LM_SOURCE_DIR "/configs/default.toml";
    bool play = false;
    bool check_shading = false;
    bool smoke = false;
    bool frame_times = false;
    bool allow_software_renderer = false;
};

constexpr float background_r = 0.10f;
constexpr float background_g = 0.12f;
constexpr float background_b = 0.15f;

// Handles pending events and notes typed keys. Returns false when the app should quit.
bool process_events(SDL_Window* window, std::string& typed) {
    bool keep_running = true;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_KEY_DOWN) {
            note_typed_key(typed, event.key);
        }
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

// The groups of controls over the picture, and the open panel.
void draw_groups(ControlsState& controls, lm::MapRenderer& map, const PlaneModels& planes,
                 Pictures& pictures, ViewState& views, lm::ViewportPx viewport) {
    colour_group(controls, map, views);
    numbers(controls, views, map, viewport);
    bar(controls);
    top_buttons(controls);
    view_group(controls, views, map, viewport);
    plane_choice(controls, views, planes, pictures);
    const double exaggeration = views.exaggeration;
    open_panel(controls, views);
    if (views.exaggeration != exaggeration) {
        anchor_before_heights(views, exaggeration, controls.map, map, viewport);
    }
    flight_tooltip(views);
}

// Takes the frame's input and the worker's pictures, and builds the controls.
void build_ui(SDL_Window* window, ControlsState& controls, lm::MapRenderer& map,
              lm::TerrainRenderer& terrain, const PlaneModels& planes, Pictures& pictures,
              ViewState& views, ViewDrags& drags, const std::string& typed, const FrameSize& frame) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    controls.places.new_frame();
    pictures.new_frame();
    const Page page_before = controls.open_page;
    // First, so that the whole frame sees one map.
    const lm::MapExtent shown = map.extent();
    if (apply_sim_update(controls, map, terrain)) {
        seat_target(views, controls.map);
        drags.wheel.reset();
        leave_flight(controls, views, map, frame.viewport);
    }
    take_picked_file(controls);
    go_on_when_settled(controls);
    handle_keys(controls, views, map, frame.viewport, typed);
    fly_on(controls, views, map, frame.viewport, window);
    handle_view_input(views, drags, controls, map, frame);
    // What was open when the frame began, so that it is not drawn over a button just pressed.
    const Page page = controls.open_page;
    if (page != Page::none) {
        page == Page::new_map ? new_map_page(controls, pictures) : worlds_page(controls, pictures);
        open_panel(controls, views);
    } else if (in_flight(views)) {
        flight_line(controls, views);
    } else if (!controls.hidden) {
        draw_groups(controls, map, planes, pictures, views, frame.viewport);
    }
    show_wanted_help(controls);
    if (!in_flight(views) || controls.status_is_error) {
        message_box(controls);
    }
    // A new grid is refitted. The same grid keeps the view, so that two seeds
    // can be compared in place.
    if (!same_grid(shown, map.extent())) {
        views.flat = lm::fit_view(map.extent(), frame.viewport);
        views.camera_fitted = false;
        controls.pin.reset();
    }
    update_camera(views, controls.map, map, frame.viewport);
    if (page == Page::none) {
        if (!in_flight(views)) {
            probe_card(controls, views, map, frame);
        }
        corner_button(controls, views);
    }
    controls.list_was_open = ImGui::IsPopupOpen(
        "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    order_windows();
    if (page_before == Page::worlds && controls.open_page != page_before) {
        pictures.clear();
    }
    ImGui::Render();
}

// Draws the 2D map, or by way of scene the 3D view, in flight with the plane, and asks the worker
// for the detail it needs.
void draw_view(ControlsState& controls, const lm::MapRenderer& map,
               lm::TerrainRenderer& terrain, const PlaneModels& planes, lm::SceneTarget& scene,
               lm::SmoothEdges& edges,
               ViewState& views, lm::ViewportPx viewport) {
    if (views.mode == ViewMode::map_2d) {
        map.draw(views.flat, viewport, background_r, background_g, background_b);
    } else {
        scene.bind(viewport);
        const lm::DetailSource detail = lm::detail_of(controls.map);
        const lm::EyeView eye = shown_eye(views);
        std::optional<lm::EyeView> ahead;
        if (views.flight.ahead) {
            ahead.emplace(*views.flight.ahead);
        }
        views.drawn = terrain.draw(map, eye, viewport, views.exaggeration,
                                   views.detail ? &detail : nullptr, views.look,
                                   ahead ? &*ahead : nullptr);
        if (in_flight(views)) {
            const FlightView& flight = views.flight;
            planes.of(*flight.plane.kind)
                .draw_smooth(edges,
                             lm::plane_place(flight.plane, views.exaggeration,
                                             flight.propeller_rad),
                             eye, viewport, views.exaggeration, map.sea_level_m());
        }
        scene.copy_to_window();
    }
    controls.sim.want_detail(wanted_detail(views, viewport));
}

// Draws the view and the built UI into the back buffer, taking a screenshot that
// was asked for. scene is where the 3D view is drawn first.
void draw_frame(ControlsState& controls, const lm::MapRenderer& map,
                lm::TerrainRenderer& terrain, const PlaneModels& planes, lm::SceneTarget& scene,
                lm::SmoothEdges& edges,
                ViewState& views, lm::ViewportPx viewport) {
    lm::clear_framebuffer(viewport.width, viewport.height, background_r, background_g,
                          background_b);
    // A page covers the window, but a picture can be asked for on it.
    if (!controls.places.now.contains("page") || controls.screenshot_requested) {
        draw_view(controls, map, terrain, planes, scene, edges, views, viewport);
    }
    // Before ImGui draws: the picture has none of the controls.
    if (controls.screenshot_requested) {
        save_screenshot(controls, views, viewport);
    }
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// Frames until the window is closed. Returns the app's exit status.
// With smoke, its script is advanced after every frame and ends the loop.
int main_loop(SDL_Window* window, ControlsState& controls, lm::MapRenderer& map,
              lm::TerrainRenderer& terrain, const PlaneModels& planes, lm::SceneTarget& scene,
              lm::SmoothEdges& edges,
              Pictures& pictures, ViewState& views, Smoke* smoke) {
    bool view_fitted = false;
    ViewDrags drags;
    std::string typed;
    while (process_events(window, typed)) {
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

        build_ui(window, controls, map, terrain, planes, pictures, views, drags, typed, *frame);
        typed.clear();
        draw_frame(controls, map, terrain, planes, scene, edges, views, frame->viewport);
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

// Where worlds, exports and screenshots go, unless --smoke takes them elsewhere.
void use_default_paths(ControlsState& controls) {
    controls.worlds_dir = LM_SOURCE_DIR "/out/worlds";
    controls.export_dir = LM_SOURCE_DIR "/out/export";
    controls.screenshot_dir = LM_SOURCE_DIR "/out/screenshots";
}

int run(const Options& options) {
    // The map comes first, so a bad config is reported without opening a window.
    // Any failure up to the first upload ends the program.
    ControlsState controls;
    controls.defaults = lm::load_config(LM_SOURCE_DIR "/configs/default.toml");
    controls.settings = lm::load_config(options.config);
    controls.map = lm::generate_map(controls.settings);
    use_default_paths(controls);
    std::optional<Smoke> smoke;
    if (options.smoke) {
        smoke.emplace(LM_SOURCE_DIR "/out/smoke", controls);  // takes over the paths
    }

    AppWindow app;
    // --check-shading and --frame-times draw offscreen.
    if (!open_window(app, options.check_shading || options.frame_times) ||
        !check_renderer(options.allow_software_renderer)) {
        return 1;
    }

    // Declared after the window, so they are destroyed while the context exists.
    lm::MapRenderer map(LM_SHADER_DIR);
    lm::TerrainRenderer terrain(LM_SHADER_DIR);
    const PlaneModels planes(LM_SHADER_DIR, LM_MODEL_DIR);
    lm::SceneTarget scene;
    lm::SmoothEdges edges;
    Pictures pictures;
    upload_map(map, controls.map);
    if (options.check_shading) {
        return check_shading(map, controls.map.elevation, terrain,
                             lm::read_model(LM_MODEL_DIR "/plane.model"));
    }
    if (options.frame_times) {
        return frame_times(map, controls.map, controls.settings, planes);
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
    const int status = main_loop(app.window.get(), controls, map, terrain, planes, scene, edges,
                                 pictures, views, smoke ? &*smoke : nullptr);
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
        } else if (arg == "--frame-times") {
            options.frame_times = true;
        } else if (arg == "--config") {
            if (i + 1 == argc) {
                std::fprintf(stderr, "landmotun: --config needs a file\n%s", usage().c_str());
                return 2;
            }
            options.config = argv[++i];
        } else if (arg == "--help") {
            std::fputs(usage().c_str(), stdout);
            return 0;
        } else {
            std::fprintf(stderr, "landmotun: unknown argument '%s'\n%s", argv[i],
                         usage().c_str());
            return 2;
        }
    }
    if (options.smoke && (options.play || options.check_shading || options.frame_times)) {
        std::fprintf(stderr, "landmotun: --smoke cannot be combined with --play, "
                             "--check-shading or --frame-times\n%s", usage().c_str());
        return 2;
    }
    try {
        lm::set_pool_gives_way(true);  // to the window
        return run(options);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "landmotun: %s\n", error.what());
        return 1;
    }
}
