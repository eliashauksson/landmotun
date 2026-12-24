// Stepping the map from the app: the panel's Run section, putting the worker's
// pictures and new maps on screen, and the on-screen time. The worker itself is
// session/sim_thread.hpp; it never touches GL, so every upload happens here.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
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
    double max_steps_per_second = 0.0;  // 0: no limit
    std::optional<LastPicture> last;    // unset for a map not yet stepped
    PictureStats stats;
};

// Starts the run with the panel's [time], [erosion], [valley_floors], [hillslope] and [delta]
// (lm::run_config), or says in the panel why not.
void start_run(ControlsState& state);

// One more step, as the Step button does it, or says in the panel why not.
void step_action(ControlsState& state);

// Takes what the worker has made and puts it on screen: a picture's map goes to renderer
// and its tiles to terrain, so that both are drawn from the same frame on. Call it once a
// frame.
// A new map replaces state.map only if its upload succeeds, and only then is
// the worker given its world. Returns whether a new map is now on screen.
bool apply_sim_update(ControlsState& state, lm::MapRenderer& renderer,
                      lm::TerrainRenderer& terrain);

// The panel's "Run" section.
void run_section(ControlsState& state);

// A line of text in a box in a right-hand corner of the window, so that it
// shows with the panel collapsed too.
void corner_notice(const char* text, bool top);

// The simulated time, in the upper right corner, once a map has been stepped.
void time_notice(const ControlsState& state);

// To stdout; nothing if no run played.
void print_picture_stats(const PictureStats& stats);
