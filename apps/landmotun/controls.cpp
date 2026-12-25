#include "controls.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "core/units.hpp"
#include "io/config.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/screenshot.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "render/gl_context.hpp"
#include "session/failure.hpp"
#include "sim/drainage.hpp"
#include "sim/geology.hpp"
#include "sim/hillshade.hpp"

namespace {

namespace fs = std::filesystem;

// In font sizes.
constexpr float path_width = 24.0f;
constexpr float text_width = 30.0f;

constexpr std::size_t messages_kept = 3;

std::string save(const ControlsState& state) {
    const fs::path path = state.snapshot_path;
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path());
    }
    // As `lmcli route --save`: the water goes along as records, for scripts.
    lm::Snapshot snapshot = lm::to_snapshot(state.map.world, state.map.config_text);
    lm::add_drainage_fields(snapshot, state.map.water->drainage);
    lm::add_lake_depth_field(snapshot, state.map.water->fill);
    lm::write_snapshot(path, snapshot);
    // While a run plays, the map is the last picture of it.
    return "saved " + path.string() + " (at " +
           lm::toml_float(state.map.world.time_s / lm::seconds_per_year) + " yr)";
}

std::string export_files(const ControlsState& state) {
    const lm::Field2D<double>& z = state.map.elevation;
    // The same files as `lmcli generate`, plus sediment.pgm if there is sediment.
    lm::write_exports(state.export_dir, z, state.map.world.sediment, lm::hillshade(z),
                      state.map.config_text);
    return "exported to " + state.export_dir;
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
    return "screenshot " + path.string();
}

void generate_row(ControlsState& state) {
    const std::optional<std::string> problem = lm::config_problem(state.settings);
    ImGui::BeginDisabled(problem || state.run.status.busy);
    if (ImGui::Button("Generate")) {
        generate_action(state);
    }
    ImGui::EndDisabled();
    if (state.generate_seconds) {
        ImGui::SameLine();
        ImGui::Text("generated in %.3f s", *state.generate_seconds);
    }
    if (problem) {
        ImGui::TextColored(error_colour, "%s", problem->c_str());
    }
}

void files_section(ControlsState& state) {
    ImGui::SeparatorText("Files");
    ImGui::PushItemWidth(ImGui::GetFontSize() * path_width);
    path_field("snapshot", state.snapshot_path, state.snapshot_field);
    // Not while a new map is made: Save could overwrite the file being loaded.
    ImGui::BeginDisabled(state.run.status.busy);
    if (ImGui::Button("Save")) {
        save_action(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        load_action(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Browse...")) {
        browse_action(state);
    }
    ImGui::EndDisabled();
    ImGui::InputText("export folder", &state.export_dir);
    if (ImGui::Button("Export")) {
        export_action(state);
    }
    ImGui::PopItemWidth();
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
                    map.water->discharge_per_m2(), lm::cell_gravels(detail_of(map)));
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
        state, "Generate",
        [&] {
            state.sim.generate(state.settings);
            return std::string("generating...");
        },
        true);
}

void save_action(ControlsState& state) {
    run_action(state, "Save", [&] { return save(state); });
}

void load_action(ControlsState& state) {
    run_action(
        state, "Load",
        [&] {
            state.sim.load(state.snapshot_path, state.settings);
            return "loading " + state.snapshot_path + "...";
        },
        true);
}

void browse_action(ControlsState& state) {
    open_snapshot_dialog(state.picked, state.snapshot_path);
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
        report_error(state, "Browse failed: " + *error);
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
    run_action(state, "Screenshot", [&] { return screenshot(state, views, viewport); });
}

void controls_panel(ControlsState& state) {
    const ImGuiViewport* main_viewport = ImGui::GetMainViewport();
    // Below the numbers, or the legend, which is as high as the button beside it or stands below
    // that.
    const float top =
        edge_below(state.places, last_box(state.places, "numbers") ? "numbers" : "legend");
    ImGui::SetNextWindowPos(ImVec2(main_viewport->WorkPos.x + place_gap(), top));
    // It ends above the bar; it scrolls instead.
    const float height = edge_above(state.places, "bar") - top;
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(0.0f, 0.0f), ImVec2(main_viewport->WorkSize.x, std::max(height, 0.0f)));
    if (ImGui::Begin("Map", nullptr,
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        // Errors and paths can be long, and would widen the window.
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * text_width);
        if (ImGui::Button("Screenshot (F12)")) {
            state.screenshot_requested = true;
        }
        // Not while a new map is made: Load replaces them when it is done.
        ImGui::BeginDisabled(state.run.status.busy);
        settings_section(state.settings);
        ImGui::EndDisabled();
        generate_row(state);
        files_section(state);
        ImGui::PopTextWrapPos();
    }
    mark_window(state.places, "panel");
    ImGui::End();
}
