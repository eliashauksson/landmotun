#include "run_controls.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

#include "controls.hpp"
#include "core/timer.hpp"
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
    stats.texels_s += picture.texels_s;
    stats.upload_s += picture.upload_s;
}

// Sends the next part of a map's texels and then of its tiles, and returns whether all are
// there.
bool send_part(Arriving& arriving, std::size_t bytes, lm::MapRenderer& renderer,
               lm::TerrainRenderer& terrain, lm::MapTexels& texels,
               std::optional<lm::PictureDetail>* detail) {
    const bool has_tiles = detail != nullptr && *detail;
    if (!arriving.begun) {
        renderer.begin(std::move(texels));
        if (has_tiles) {
            arriving.tiles = (*detail)->tiles;
            terrain.begin(std::move((*detail)->texels));
        }
        arriving.begun = true;
    }
    // Asked in every frame, also when it is ready: a colour changed while the tiles come over has
    // to go into it too.
    const bool was_sent = std::exchange(arriving.map_sent, renderer.send(bytes));
    if (!has_tiles || !arriving.map_sent) {
        return arriving.map_sent;
    }
    return was_sent && terrain.send(bytes);
}

// Goes on with the picture that arrives. Returns whether it is done with: shown, or refused.
bool show_picture(ControlsState& state, lm::MapRenderer& renderer,
                  lm::TerrainRenderer& terrain, Arriving& arriving) {
    lm::Picture& picture = *arriving.picture;
    const auto start = Clock::now();
    bool sent = false;
    const auto failure = lm::failure_of("Drawing the world", [&] {
        sent = send_part(arriving, state.run.frame_share, renderer, terrain, picture.texels,
                         &picture.detail);
        if (sent) {
            show_map(state, renderer, std::move(picture.map));
            if (picture.detail) {
                terrain.adopt(renderer, std::move(picture.detail->cache));
            }
        }
    });
    if (failure) {
        terrain.begin({});  // frees the tiles that nobody will adopt
        pause_run(state);
        report_error(state, *failure);
        return true;
    }
    arriving.upload_s += lm::seconds_since(start);
    if (!sent) {
        return false;
    }
    const LastPicture last{.steps = picture.steps,
                           .step_s = picture.step_s,
                           .copy_s = picture.copy_s,
                           .water_s = picture.water_s,
                           .detail_s = picture.detail_s,
                           .tiles = arriving.tiles,
                           .texels_s = picture.texels_s,
                           .upload_s = arriving.upload_s};
    state.run.last = last;
    record_picture(state.run.stats, last);
    if (state.run.status.playing) {
        state.run.meter.add(Clock::now(), age_yr(state));
    }
    return true;
}

enum class NewMapIs { on_its_way, shown, refused };

NewMapIs show_new_map(ControlsState& state, lm::MapRenderer& renderer,
                      lm::TerrainRenderer& terrain, Arriving& arriving) {
    lm::NewMap& made = *arriving.new_map;
    const std::size_t pending_changes = state.run.status.pending_changes;
    bool sent = false;
    if (const auto failure = lm::failure_of("Showing the new map", [&] {
            sent = send_part(arriving, state.run.frame_share, renderer, terrain, made.texels,
                             nullptr);
        })) {
        report_error(state, *failure);
        return NewMapIs::refused;
    }
    if (!sent) {
        return NewMapIs::on_its_way;
    }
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
    return shown ? NewMapIs::shown : NewMapIs::refused;
}

// Sends and shows what this frame can of what arrives, and lets go of it once all is shown.
// Returns whether a new map is now on screen.
bool go_on_arriving(ControlsState& state, lm::MapRenderer& renderer,
                    lm::TerrainRenderer& terrain) {
    Arriving& arriving = *state.run.arriving;
    bool new_map = false;
    if (arriving.picture) {
        if (!show_picture(state, renderer, terrain, arriving)) {
            return false;
        }
        arriving.picture.reset();
        arriving.begun = false;  // the new map is still to be
        arriving.map_sent = false;
    }
    if (arriving.new_map) {
        const NewMapIs now = show_new_map(state, renderer, terrain, arriving);
        if (now == NewMapIs::on_its_way) {
            return false;
        }
        new_map = now == NewMapIs::shown;
    }
    // Last, so that it is the message that stays.
    if (arriving.error) {
        report_error(state, *arriving.error);
    }
    state.run.arriving.reset();
    return new_map;
}

// Lets go of a change that waited once a picture shows it. Nothing pending, as the value could
// also be one that was set back while the change before it still waits. So only with the status
// of this frame, which a frame that goes on with a picture doesn't ask for. And not before
// next, a picture that came with that status, if there is one, shows it too.
void drop_shown_changes(ControlsState& state, const std::optional<lm::Picture>& next = {}) {
    RunState& run = state.run;
    if (run.status.pending_changes != 0) {
        return;
    }
    const lm::Forcing& shown = state.map.world.forcing;
    const lm::Forcing& last = next ? next->map.world.forcing : shown;
    const auto drop = [&](std::optional<double>& waiting, double lm::Forcing::*value) {
        if (waiting == shown.*value && waiting == last.*value) {
            waiting.reset();
        }
    };
    drop(run.waiting_uplift, &lm::Forcing::uplift_m_per_yr);
    drop(run.waiting_rain, &lm::Forcing::rain_m_per_yr);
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
    if (state.run.status.busy || state.run.status.playing || state.run.held) {
        return;  // it would only clear the message
    }
    run_action(state, "Step", [&] {
        state.sim.step(lm::run_settings(checked_run_config(state)));
        return std::string();
    });
}

bool apply_sim_update(ControlsState& state, lm::MapRenderer& renderer,
                      lm::TerrainRenderer& terrain) {
    RunState& run = state.run;
    bool new_map = false;
    const bool sent_some = run.arriving.has_value();
    if (sent_some) {
        new_map = go_on_arriving(state, renderer, terrain);
        if (run.arriving) {
            return new_map;
        }
    }
    lm::SimUpdate update = state.sim.poll();
    run.status = update.status;
    renderer.keep_textures(run.status.playing);
    // Here as well as at the end, which a fast run never reaches: its next picture is always
    // there when one is on screen.
    drop_shown_changes(state, update.picture);
    if (update.picture || update.new_map || update.error) {
        run.arriving = Arriving{.picture = std::move(update.picture),
                                .new_map = std::move(update.new_map),
                                .error = std::move(update.error)};
        run.status.idle = false;
        run.status.busy = run.status.busy || run.arriving->new_map;
        if (sent_some) {
            return new_map;  // this frame has sent its share
        }
        new_map = go_on_arriving(state, renderer, terrain);
        if (run.arriving) {
            return new_map;
        }
        run.status.idle = update.status.idle;
        run.status.busy = update.status.busy;
    }
    if (!run.status.playing) {
        run.stats.previous.reset();
    }
    drop_shown_changes(state);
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
                "detail %.3f s (%.0f tiles), texels %.3f s, upload %.3f s\n",
                stats.step_s / n, stats.copy_s / n, stats.water_s / n, stats.detail_s / n,
                stats.tiles / n, stats.texels_s / n, stats.upload_s / n);
}
