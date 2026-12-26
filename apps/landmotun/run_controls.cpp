#include "run_controls.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

#include <imgui.h>

#include "controls.hpp"
#include "core/timer.hpp"
#include "core/units.hpp"
#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "page.hpp"
#include "session/failure.hpp"
#include "worlds_page.hpp"

namespace {

using Clock = std::chrono::steady_clock;

// The settings for the map on screen. Throws if they cannot be run.
lm::Config checked_run_config(const ControlsState& state) {
    lm::Config config = lm::run_config(state.settings, state.map);
    if (const auto problem = lm::config_problem(config)) {
        throw std::runtime_error(lm::with_names(*problem));
    }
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
    const auto failure = lm::failure_of("Drawing the world", [&] {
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
        state.run.waiting_uplift.reset();
        state.run.waiting_rain.reset();
        state.run.meter.clear();
        if (made.settings) {
            state.settings = *made.settings;
            state.process_panel.fields.clear();  // what was refused belongs to the old ones
            // A New map page that is open goes over to the loaded world's settings.
            state.new_map.config = state.settings;
            state.new_map.fields.clear();
        }
        name_world(state, made.path);
        if (made.path && state.open_page == Page::worlds) {
            show_page(state, Page::none);
        }
        if (pending_changes > 0) {
            made.message += "\nPending changes to uplift or rain were dropped: " +
                            std::to_string(pending_changes);
        }
        return made.message;
    });
    return shown;
}

// Whether a picture shows the change that waited. Nothing pending, as the value could also be
// one that was set back while the change before it still waits.
void drop_if_shown(std::optional<double>& waiting, double shown, std::size_t pending_changes) {
    if (pending_changes == 0 && waiting == shown) {
        waiting.reset();
    }
}

}  // namespace

std::int64_t shown_steps(const RunState& run) { return run.last ? run.last->steps : 0; }

void play_with(ControlsState& state, const lm::Config& config) {
    // The rate last: a higher one could wake the worker for a step of the old length.
    const double rate = lm::steps_per_second(state.run.pace_yr_per_s, config.time.dt_yr);
    state.sim.play(lm::run_settings(config));
    state.sim.set_max_steps_per_second(rate);
    // Before the next poll says so, for a value changed in this same frame (change_run).
    state.run.status.playing = true;
    state.run.started_with = config;
    state.run.meter.clear();
}

std::optional<std::string> change_run(ControlsState& state,
                                      const std::function<void(lm::Config&)>& edit) {
    if (state.run.status.playing && state.run.started_with) {
        lm::Config config = *state.run.started_with;
        edit(config);
        if (const auto problem = lm::config_problem(config)) {
            return lm::with_names(*problem);
        }
        play_with(state, config);
    }
    edit(state.settings);
    return std::nullopt;
}

void start_run(ControlsState& state) {
    run_action(state, "Play", [&] {
        play_with(state, checked_run_config(state));
        state.run.stats.previous = Clock::now();
        return std::string();
    });
}

void pause_run(ControlsState& state) {
    state.sim.pause();
    // At once, or a value changed in this same frame would play on (change_run).
    state.run.status.playing = false;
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
    const lm::Forcing& forcing = state.map.world.forcing;
    drop_if_shown(state.run.waiting_uplift, forcing.uplift_m_per_yr,
                  update.status.pending_changes);
    drop_if_shown(state.run.waiting_rain, forcing.rain_m_per_yr, update.status.pending_changes);
    // Last, so that it is the message that stays.
    if (update.error) {
        report_error(state, *update.error);
    }
    return new_map;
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
