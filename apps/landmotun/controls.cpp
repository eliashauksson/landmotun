#include "controls.hpp"

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "core/sea_level.hpp"
#include "core/units.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/screenshot.hpp"
#include "render/gl_context.hpp"
#include "session/failure.hpp"
#include "sim/geology.hpp"
#include "sim/hillshade.hpp"

namespace {

namespace fs = std::filesystem;

constexpr std::size_t messages_kept = 3;

std::string export_files(const ControlsState& state) {
    // A saved world's files go under its own name.
    const std::string name = world_saved(state) && !state.worlds.typed ? state.world_name
                                                                       : checked_name(state);
    const fs::path folder = lm::unused_path(state.export_dir, name, {""});
    const lm::Field2D<double>& z = state.map.elevation;
    // The same files as `lmcli generate`, plus sediment.pgm if there is sediment.
    lm::write_exports(folder, z, state.map.world.sediment, lm::hillshade(z),
                      state.map.config_text);
    return "exported to " + folder.string();
}

std::string screenshot(const ControlsState& state, const ViewState& views,
                       lm::ViewportPx viewport) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_r(&now, &local) == nullptr) {
        throw std::runtime_error("the local time is not available");
    }
    const std::vector<std::uint8_t> pixels =
        lm::flip_rows(lm::read_framebuffer_rgb(viewport.width, viewport.height), viewport.width,
                      viewport.height, 3);
    const fs::path folder = state.screenshot_dir;
    fs::create_directories(folder);
    const fs::path path = lm::unused_path(
        folder, lm::screenshot_file_name(local, views.mode == ViewMode::terrain_3d,
                                         views.exaggeration,
                                         views.drawn.rivers == lm::Look::scenic));
    lm::write_png8(path, viewport.width, viewport.height, 3, pixels);
    return "picture saved to " + path.string();
}

struct StatusKind {
    bool is_error = false;
    bool is_work = false;
};

// The one place that sets the status, so that its age and kind belong to its text.
void set_status(ControlsState& state, std::string text, StatusKind kind) {
    state.status = std::move(text);
    state.status_is_error = kind.is_error;
    state.status_is_work = kind.is_work;
    state.status_since = std::chrono::steady_clock::now();
    if (!state.status.empty() && !kind.is_work) {
        state.messages.push_back(state.status);
        if (state.messages.size() > messages_kept) {
            state.messages.pop_front();
        }
    }
}

}  // namespace

void switch_detail(ViewState& views, const ControlsState& state, bool on) {
    views.detail = on;
    seat_target(views, state.map);
}

void upload_map(lm::MapRenderer& renderer, const lm::MapData& map) {
    renderer.upload(map.elevation, map.water->fill, map.water->drainage.area_m2,
                    map.water->routing.receiver, map.world.uplift_factor, map.world.sediment,
                    lm::rock_k_factor(map.world.bedrock, map.world.geology),
                    map.water->discharge_per_m2(), lm::cell_gravels(detail_of(map)),
                    lm::lowest_sea_level(map.world.sea));
}

void show_map(ControlsState& state, lm::MapRenderer& renderer, lm::MapData&& next) {
    upload_map(renderer, next);
    // A ground colour the new map lacks goes back to natural: a world without an uplift map or
    // rock layers, or no room on the GPU.
    renderer.set_ground_colour(renderer.drawn_layers().ground);
    state.map = std::move(next);
}

void report_error(ControlsState& state, std::string message) {
    std::fprintf(stderr, "landmotun: %s\n", message.c_str());
    set_status(state, std::move(message), {.is_error = true});
}

void run_action(ControlsState& state, const char* name,
                const std::function<std::string()>& action, bool starts_work) {
    std::string outcome;
    if (const auto failure = lm::failure_of(name, [&] { outcome = action(); })) {
        report_error(state, *failure);
        return;
    }
    set_status(state, std::move(outcome), {.is_work = starts_work});
}

void generate_action(ControlsState& state) {
    run_action(
        state, "Making the new map",
        [&] {
            state.sim.generate(state.settings);
            return std::string("making the new map...");
        },
        true);
}

double age_yr(const ControlsState& state) {
    return state.map.world.time_s / lm::seconds_per_year;
}

bool world_saved(const ControlsState& state) {
    return state.saved_at_steps == state.run.status.steps;
}

bool world_would_be_lost(const ControlsState& state) {
    // A step can be done before its picture is here.
    return !world_saved(state) &&
           (state.map.world.time_s > 0.0 || state.run.status.steps > 0);
}

void open_world(ControlsState& state, const std::string& path) {
    if (state.run.status.busy) {
        return;
    }
    replace_world(state, [&state, path] {
        run_action(
            state, "Opening the saved world",
            [&] {
                state.sim.load(path, state.settings);
                return "opening " + path + "...";
            },
            true);
    });
}

void load_action(ControlsState& state) {
    if (!state.snapshot_path.empty()) {
        open_world(state, state.snapshot_path);
    }
}

void browse_action(ControlsState& state) {
    open_snapshot_dialog(state.picked,
                         state.snapshot_path.empty() ? state.worlds_dir : state.snapshot_path);
}

void take_picked_file(ControlsState& state) {
    std::optional<std::string> error;
    std::optional<std::string> path;
    {
        const std::lock_guard<std::mutex> lock(state.picked->mutex);
        error = std::exchange(state.picked->error, std::nullopt);
        if (!state.run.status.busy) {
            path = std::exchange(state.picked->path, std::nullopt);
        }
    }
    if (error) {
        report_error(state, "Opening the file picker failed: " + *error);
    }
    if (path) {
        replace_path(state.snapshot_path, std::move(*path), state.snapshot_field);
        load_action(state);
    }
}

void export_action(ControlsState& state) {
    run_action(state, "Export", [&] { return export_files(state); });
}

void save_screenshot(ControlsState& state, const ViewState& views, lm::ViewportPx viewport) {
    state.screenshot_requested = false;
    run_action(state, "Saving the picture", [&] { return screenshot(state, views, viewport); });
}
