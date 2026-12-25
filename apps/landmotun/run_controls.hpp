// Stepping the map from the app: what Play and Step hand to the worker, putting its
// pictures and new maps on screen, and the notice in the corner. The bar (bar.hpp) has the
// buttons. The worker itself is
// session/sim_thread.hpp; it never touches GL, so every upload happens here.
#pragma once

#include <functional>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "core/config.hpp"
#include "places.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "session/pace.hpp"
#include "session/sim_thread.hpp"

struct ControlsState;

// Wall-clock figures of the pictures shown while a run played, printed at exit.
struct PictureStats {
    std::size_t pictures = 0;
    double interval_s = 0.0;  // between one picture and the next, summed
    double longest_s = 0.0;   // the longest such interval
    double step_s = 0.0;      // the rest: summed over the pictures
    double copy_s = 0.0;
    double water_s = 0.0;
    double detail_s = 0.0;
    double tiles = 0.0;
    double upload_s = 0.0;
    // When the last picture was shown, or Play pressed; unset while stopped.
    std::optional<std::chrono::steady_clock::time_point> previous;
};

struct LastPicture {
    std::int64_t steps = 0;
    double step_s = 0.0;
    double copy_s = 0.0;
    double water_s = 0.0;
    double detail_s = 0.0;
    std::size_t tiles = 0;  // of the ground between the cells, that it brought
    double upload_s = 0.0;  // of the map and the tiles
};

struct RunState {
    lm::SimStatus status;  // as of the last apply_sim_update
    double pace_yr_per_s = lm::start_pace_yr_per_s;  // one of lm::paces_yr_per_s
    lm::PaceMeter meter;                             // of the pictures while playing
    // What play_with last gave the worker; unset for a map not yet played.
    std::optional<lm::Config> started_with;
    // Queued by change_forcing (forcing_panel.hpp) and not yet in the picture shown, in the
    // world's units.
    std::optional<double> waiting_uplift;
    std::optional<double> waiting_rain;
    std::optional<LastPicture> last;    // unset for a map not yet stepped
    PictureStats stats;
};

// Gives the worker config, which must be one that lm::check_config takes, and the pace to
// play at. A run under way goes on with it from its next step.
void play_with(ControlsState& state, const lm::Config& config);

// Makes an edit to the settings, and while playing also to the config that the run was started
// with, which then goes on from its next step. So a wrong value elsewhere in the settings
// neither blocks the edit nor gets into the run. Returns why the run cannot take it; then
// nothing is changed.
std::optional<std::string> change_run(ControlsState& state,
                                      const std::function<void(lm::Config&)>& edit);

// Starts the run at the bar's pace, with its step size and the values under Processes
// (lm::run_config), or says why not.
void start_run(ControlsState& state);

// One more step, as the Step button does it, or says why not. Nothing while playing or while
// a map is made.
void step_action(ControlsState& state);

// Takes what the worker has made and puts it on screen: a picture's map goes to renderer
// and its tiles to terrain, so that both are drawn from the same frame on. Call it once a
// frame.
// A new map replaces state.map only if its upload succeeds, and only then is
// the worker given its world. Returns whether a new map is now on screen.
bool apply_sim_update(ControlsState& state, lm::MapRenderer& renderer,
                      lm::TerrainRenderer& terrain);

// Text in a box at the right of the window with its lower edge at bottom, in front of every
// window, or behind them all while a list is open. Recorded as "notice".
void corner_notice(const char* text, float bottom, Places& places);

// To stdout; nothing if no run played.
void print_picture_stats(const PictureStats& stats);
