#include "run_controls.hpp"

#include <algorithm>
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

// The panel's settings for the map on screen. Throws if they cannot be run.
lm::Config checked_run_config(const ControlsState& state) {
    lm::Config config = lm::run_config(state.settings, state.map);
    lm::check_config(config);
    return config;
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
    if (state.run.status.playing) {
        state.run.meter.add(Clock::now(), state.map.world.time_s / lm::seconds_per_year);
    }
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
        state.run.started_with.reset();
        state.run.meter.clear();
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

void play_with(ControlsState& state, const lm::Config& config) {
    // The rate last: a higher one could wake the worker for a step of the old length.
    const double rate = lm::steps_per_second(state.run.pace_yr_per_s, config.time.dt_yr);
    state.sim.play(lm::run_settings(config));
    state.sim.set_max_steps_per_second(rate);
    state.run.started_with = config;
    state.run.meter.clear();
}

void start_run(ControlsState& state) {
    run_action(state, "Play", [&] {
        play_with(state, checked_run_config(state));
        state.run.stats.previous = Clock::now();
        return std::string();
    });
}

void step_action(ControlsState& state) {
    if (state.run.status.busy || state.run.status.playing) {
        return;  // it would only clear the message
    }
    run_action(state, "Step", [&] {
        state.sim.step(lm::run_settings(checked_run_config(state)));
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
    // Last, so that it is the message that stays.
    if (update.error) {
        report_error(state, *update.error);
    }
    return new_map;
}

void forcing_section(ControlsState& state) {
    const RunState& run = state.run;
    const lm::World& world = state.map.world;
    ImGui::SeparatorText("Uplift and rain");
    ImGui::BeginDisabled(run.status.busy);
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

void corner_notice(const char* text, float bottom, Places& places) {
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const float pad = 0.4f * ImGui::GetFontSize();
    const ImVec2 high(window->WorkPos.x + window->WorkSize.x - place_gap(), bottom);
    const ImVec2 low(high.x - size.x - 2.0f * pad, high.y - size.y - 2.0f * pad);
    // In front of all windows, but behind them while a list is open, which it could cover.
    const bool list_open = ImGui::IsPopupOpen(
        "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    ImDrawList* draw =
        list_open ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
    draw->AddRectFilled(low, high, IM_COL32(0, 0, 0, 180));
    draw->AddText(ImVec2(low.x + pad, low.y + pad), IM_COL32(255, 220, 90, 255), text);
    places.now["notice"] = {low, high};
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
