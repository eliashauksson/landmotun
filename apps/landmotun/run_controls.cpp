#include "run_controls.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

#include <imgui.h>

#include "controls.hpp"
#include "core/timer.hpp"
#include "core/units.hpp"
#include "help.hpp"
#include "io/config.hpp"
#include "session/failure.hpp"
#include "sim/commands.hpp"

namespace {

using Clock = std::chrono::steady_clock;

lm::RunSettings panel_run_settings(const ControlsState& state) {
    const lm::Config config = lm::run_config(state.settings, state.map);
    lm::check_config(config);
    return lm::run_settings(config);
}

void record_picture(PictureStats& stats, const LastPicture& picture) {
    if (!stats.previous) {
        return;
    }
    const double interval = lm::seconds_since(*stats.previous);
    stats.previous = Clock::now();
    ++stats.pictures;
    stats.interval_s += interval;
    stats.longest_s = std::max(stats.longest_s, interval);
    stats.step_s += picture.step_s;
    stats.copy_s += picture.copy_s;
    stats.water_s += picture.water_s;
    stats.detail_s += picture.detail_s;
    stats.tiles += static_cast<double>(picture.tiles);
    stats.upload_s += picture.upload_s;
}

void show_picture(ControlsState& state, lm::MapRenderer& renderer,
                  lm::TerrainRenderer& terrain, lm::Picture&& picture) {
    LastPicture last{.steps = picture.steps,
                     .step_s = picture.step_s,
                     .copy_s = picture.copy_s,
                     .water_s = picture.water_s,
                     .detail_s = picture.detail_s,
                     .tiles = picture.detail ? picture.detail->tiles.size() : 0};
    const auto start = Clock::now();
    const auto failure = lm::failure_of("Picture", [&] {
        show_map(state, renderer, std::move(picture.map));
        if (picture.detail) {
            terrain.adopt(renderer, std::move(picture.detail->cache), picture.detail->tiles);
        }
    });
    if (failure) {
        state.sim.pause();
        report_error(state, *failure);
        return;
    }
    last.upload_s = lm::seconds_since(start);
    state.generate_seconds.reset();  // no longer the generated map
    state.run.last = last;
    record_picture(state.run.stats, last);
}

// Returns whether the new map is now on screen.
bool show_new_map(ControlsState& state, lm::MapRenderer& renderer, lm::NewMap&& made,
                  std::size_t pending_changes) {
    bool shown = false;
    run_action(state, "Showing the new map", [&] {
        show_map(state, renderer, std::move(made.map));
        shown = true;
        state.sim.adopt(std::move(made.world));
        state.run.last.reset();
        if (made.settings) {
            state.settings = *made.settings;
            state.generate_seconds.reset();
        } else {
            state.generate_seconds = made.seconds;
        }
        if (pending_changes > 0) {
            made.message += "\n" + std::to_string(pending_changes) +
                            " forcing changes not yet applied were dropped";
        }
        return made.message;
    });
    return shown;
}

void apply_forcing_button(ControlsState& state, const char* label, lm::CommandKind kind,
                          double value) {
    if (ImGui::Button(label)) {
        run_action(state, label, [&] {
            state.sim.set_forcing_now(kind, value);
            return std::string(label) + ": queued for the next step";
        });
    }
    help_marker("run", label);
}

}  // namespace

void start_run(ControlsState& state) {
    run_action(state, "Play", [&] {
        state.sim.play(panel_run_settings(state));
        state.run.stats.previous = Clock::now();
        return std::string();
    });
}

void step_action(ControlsState& state) {
    run_action(state, "Step", [&] {
        state.sim.step(panel_run_settings(state));
        return std::string();
    });
}

bool apply_sim_update(ControlsState& state, lm::MapRenderer& renderer,
                      lm::TerrainRenderer& terrain) {
    lm::SimUpdate update = state.sim.poll();
    state.run.status = update.status;
    if (update.picture) {
        show_picture(state, renderer, terrain, std::move(*update.picture));
    }
    if (!update.status.playing) {
        state.run.stats.previous.reset();
    }
    const bool new_map =
        update.new_map &&
        show_new_map(state, renderer, std::move(*update.new_map), update.status.pending_changes);
    // Last, so that it is what stays in the panel.
    if (update.error) {
        report_error(state, *update.error);
    }
    return new_map;
}

void run_section(ControlsState& state) {
    RunState& run = state.run;
    ImGui::SeparatorText("Run");
    ImGui::BeginDisabled(run.status.busy);
    if (run.status.playing) {
        if (ImGui::Button("Pause")) {
            state.sim.pause();
        }
    } else if (ImGui::Button("Play")) {
        start_run(state);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(run.status.playing);
    if (ImGui::Button("Step")) {
        step_action(state);
    }
    ImGui::EndDisabled();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * input_width);
    if (ImGui::InputDouble("max steps per second", &run.max_steps_per_second, 0.0, 0.0, "%.6g")) {
        if (!(std::isfinite(run.max_steps_per_second) && run.max_steps_per_second > 0.0)) {
            run.max_steps_per_second = 0.0;
        }
        state.sim.set_max_steps_per_second(run.max_steps_per_second);
    }
    help_marker("run", "max steps per second");
    if (run.max_steps_per_second == 0.0) {
        ImGui::TextDisabled("0: no limit");
    }

    const lm::World& world = state.map.world;
    ImGui::Text("time %.10g yr, %lld steps", world.time_s / lm::seconds_per_year,
                static_cast<long long>(run.last ? run.last->steps : 0));
    ImGui::Text("world: uplift %.6g m/yr, rain %.6g m/yr", world.forcing.uplift_m_per_yr,
                world.forcing.rain_m_per_yr);
    apply_forcing_button(state, "Apply uplift", lm::CommandKind::set_uplift_rate,
                         state.settings.uplift.rate_m_per_yr);
    ImGui::SameLine();
    apply_forcing_button(state, "Apply rain", lm::CommandKind::set_rain,
                         state.settings.climate.rain_m_per_yr);
    if (run.status.pending_changes > 0) {
        ImGui::Text("%zu changes waiting for the next step", run.status.pending_changes);
    }
    ImGui::EndDisabled();
    if (run.last) {
        const LastPicture& last = *run.last;
        ImGui::Text("step %.0f ms; picture: copy %.0f, water %.0f, detail %.0f (%zu tiles), "
                    "upload %.0f ms",
                    1000.0 * last.step_s, 1000.0 * last.copy_s, 1000.0 * last.water_s,
                    1000.0 * last.detail_s, last.tiles, 1000.0 * last.upload_s);
    } else {
        ImGui::TextDisabled("step -");
    }
}

void corner_notice(const char* text, bool top) {
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const float pad = 0.4f * ImGui::GetFontSize();
    const float right = window->WorkPos.x + window->WorkSize.x - pad;
    const float y = top ? window->WorkPos.y + 2.0f * pad
                        : window->WorkPos.y + window->WorkSize.y - 2.0f * pad - size.y;
    const ImVec2 at(right - size.x - pad, y);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(at.x - pad, at.y - pad), ImVec2(right, at.y + size.y + pad),
                        IM_COL32(0, 0, 0, 180));
    draw->AddText(at, IM_COL32(255, 220, 90, 255), text);
}

void time_notice(const ControlsState& state) {
    const double years = state.map.world.time_s / lm::seconds_per_year;
    const lm::SimStatus& status = state.run.status;
    if (years == 0.0 && !status.playing) {
        return;
    }
    // After Pause, a step or its picture may still be on the way.
    const char* note = status.playing ? "" : status.idle ? " (paused)" : " (working...)";
    char text[64];
    std::snprintf(text, sizeof text, "%.10g yr%s", years, note);
    corner_notice(text, true);
}

void print_picture_stats(const PictureStats& stats) {
    if (stats.pictures == 0) {
        return;
    }
    const double n = static_cast<double>(stats.pictures);
    std::printf("pictures while playing: %zu\n", stats.pictures);
    std::printf("  interval:  mean %.3f s, longest %.3f s\n", stats.interval_s / n,
                stats.longest_s);
    std::printf("  mean per picture: step %.3f s, copy %.3f s, water %.3f s, "
                "detail %.3f s (%.0f tiles), upload %.3f s\n",
                stats.step_s / n, stats.copy_s / n, stats.water_s / n, stats.detail_s / n,
                stats.tiles / n, stats.upload_s / n);
}
