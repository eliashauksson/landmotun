// Stepping the map from the app: what Play and Step hand to the worker, and
// putting its pictures and new maps on screen. The bar (bar.hpp) has the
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
    double texels_s = 0.0;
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
    double texels_s = 0.0;  // of making what the graphics card gets of the map
    double upload_s = 0.0;  // of sending that and the tiles, over all its frames
};

// What the worker has made and is on its way to the screen, over as many frames as it needs
// (SENDING, render/map_view.hpp). The map on screen stays the state's until it is there.
struct Arriving {
    std::optional<lm::Picture> picture;  // goes first
    std::optional<lm::NewMap> new_map;
    std::optional<std::string> error;  // reported once all is shown, so that it is what stays
    bool begun = false;     // the first of the two is being sent
    bool map_sent = false;  // all of it but its tiles
    std::size_t tiles = 0;  // that it brought
    double upload_s = 0.0;  // spent on it so far
};

// What one frame sends of a map, and after it of its tiles, so that the window does not stand
// still. A cell takes some 26 bytes with its colour: up to about 800 x 800 cells all go in one
// frame, and 4096 x 4096 in some 27. A tile takes 39 kB, so 3000 go in some 7.
inline constexpr std::size_t bytes_per_frame = std::size_t{16} << 20;

struct RunState {
    // As of the last time the worker was asked (apply_sim_update). While something arrives it is
    // not idle, and busy if that is a new map: what is on screen is not the latest.
    lm::SimStatus status;
    std::optional<Arriving> arriving;
    std::size_t frame_share = bytes_per_frame;
    double pace_yr_per_s = lm::start_pace_yr_per_s;  // one of lm::paces_yr_per_s
    lm::PaceMeter meter;                             // of the pictures while playing
    // A flight waits for the step in progress, or is under way (flight_view.hpp): Play and Step do
    // nothing.
    bool held = false;
    // What play_with last gave the worker; unset for a map not yet played.
    std::optional<lm::Config> started_with;
    // Queued by change_forcing (forcing_panel.hpp) and not yet in the picture shown, in the
    // world's units.
    std::optional<double> waiting_uplift;
    std::optional<double> waiting_rain;
    std::optional<LastPicture> last;    // unset for a map not yet stepped
    PictureStats stats;
};

// How many steps the map on screen had.
std::int64_t shown_steps(const RunState& run);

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

// Stops a run after the step in progress.
void pause_run(ControlsState& state);

// One more step, as the Step button does it, or says why not. Nothing while playing, while
// a map is made or while the run is held.
void step_action(ControlsState& state);

// Takes what the worker has made and puts it on screen: a picture's map goes to renderer
// and its tiles to terrain, so that both are drawn from the same frame on. Call it once a
// frame: each call sends a limited part, and a large map is shown some frames after it has come.
// The worker is asked for more only then.
// A new map replaces state.map only if its upload succeeds, and only then is
// the worker given its world. Returns whether a new map is now on screen.
bool apply_sim_update(ControlsState& state, lm::MapRenderer& renderer,
                      lm::TerrainRenderer& terrain);

// To stdout; nothing if no run played.
void print_picture_stats(const PictureStats& stats);
