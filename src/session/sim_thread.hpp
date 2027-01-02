#pragma once

// The simulation's worker thread, and the handover between it and the thread
// that shows the map (the "caller"). No SDL or GL.
//
// OWNERSHIP. The worker owns the world it steps; the caller never touches it.
// The caller owns the maps it has taken with poll(). Everything that passes
// between the two is moved or copied under one mutex. Each public function is
// for the caller's thread, returns without waiting for the worker, and takes
// effect between two steps, never during one.
//
// STEPPING. Each step is lm::run with one step (sim/evolution.hpp), the same
// call `lmcli run` makes: due commands, then the step. A forcing change waits
// until the next step, which uses it as a command for the world's time then. A
// refused step changes nothing, so the change keeps waiting. It pauses the run
// and is reported, and so is a step whose rock ledger does not balance.
//
// PICTURES. A Picture is a copy of the world after a step, with its water
// computed. The worker keeps hold of that water for the next step, whose ground
// it is, so it is computed and held once: the picture and the worker (water_,
// let go of whenever the world is stepped or replaced) share it, and since both
// threads then read it, nothing changes it (MapData::water is const). Where the sea
// moves, the next step needs water of another level and finds its own (THE LEVEL OF A
// STEP, sim/evolution.hpp). While the run plays, a picture is made only when the last one
// has been taken, so that steps are not slowed by pictures nobody sees. Once the run has
// stopped, the latest state is always published. A newer picture replaces an
// untaken one.
//
// DETAIL. While the caller wants it (want_detail), a picture brings the ground finer
// than its cells with it: a TileCache filled from the picture's own map (FILLED,
// detail/tile_cache.hpp) for the camera last wanted when its water was done, raised over
// the picture's own ground as the app will raise it (lifted), and the tiles. So the map and
// its detail can be shown together, and never the detail of another map.
//
// RARER. Detail is never made coarser to save time; pictures come less often instead.
// While the run plays, a picture is not begun until as long has passed since the last
// one was made as the detail of that one took. Until then the worker steps, or waits for
// a limited step's time. So detail takes at most about half of a run's time. It goes by
// the clock and not by steps, so that a run held to few steps a second is not short of
// pictures too.
//
// TEXELS. A picture and a new map bring what the renderer draws of them (texels_of), so that the
// caller's thread has only to send it. A picture's leave out the uplift map: it is that of the
// adopted world, which the caller shows, and no step changes it.
//
// NEW MAPS. generate and load stop the run and build a map on the worker. The
// worker does not step that map's world until the caller hands it back with
// adopt, which it does only once the map is on screen. So the world being
// stepped is always the one shown.
//
// ERRORS. Nothing thrown on the worker escapes it. It is reported once by
// poll(), and the run is paused. A picture whose detail fails is shown without it.
//
// QUITTING. The destructor waits for the step, picture or new map in progress;
// none of them can be interrupted.

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "core/config.hpp"
#include "core/kept_blocks.hpp"
#include "detail/map_texels.hpp"
#include "detail/tile_cache.hpp"
#include "detail/tile_texels.hpp"
#include "session/map_data.hpp"
#include "sim/commands.hpp"
#include "sim/world.hpp"

namespace lm {

// What a run needs besides the world.
struct RunSettings {
    BoundaryConfig boundary;
    Processes processes;
    double dt_s = 0.0;        // length of a step, seconds
    std::string config_text;  // the record that goes into the maps of the run
};

// The settings of a run of this config, with the step length and the record
// as `lmcli run` makes them.
RunSettings run_settings(const Config& config);

// The view that pictures are to bring detail for.
struct WantedDetail {
    DetailCamera seen;   // as it stands before it is raised over the ground
    int near_level = 0;  // of the ground it is raised over: the one drawn nearest to the eye
};

// The finer ground of a picture's map, for TerrainRenderer::adopt.
struct PictureDetail {
    TileCache cache;
    std::size_t tiles = 0;
    TileTexels texels;  // of the tiles
};

struct Picture {
    MapData map;
    MapTexels texels;  // of the map
    std::optional<PictureDetail> detail;  // if it was wanted
    std::int64_t steps = 0;  // steps of this world since it was adopted
    double step_s = 0.0;     // wall-clock time of the last step
    double copy_s = 0.0;     // of copying the world
    double water_s = 0.0;    // of computing the copy's water
    double texels_s = 0.0;   // of making the texels
    double detail_s = 0.0;   // of choosing and making its tiles
    // From the end of making the picture before this one to the start of this one; 0 for
    // the first of a world.
    double since_last_s = 0.0;
};

struct NewMap {
    MapData map;
    MapTexels texels;  // of the map
    World world;  // a copy of map.world, to hand back with adopt
    std::optional<Config> settings;  // after load: what the app should show
    std::optional<std::filesystem::path> path;  // after load: the file
    std::string message;             // the outcome, for the user
};

struct SimStatus {
    bool playing = false;
    bool busy = false;  // a new map has been asked for and is not yet made
    // Nothing left to do: not playing or busy, and no step or new world waiting.
    // Forcing changes may still be waiting for a step.
    bool idle = false;
    std::int64_t steps = 0;           // steps of the adopted world
    std::size_t pending_changes = 0;  // forcing changes waiting for a step
};

struct SimUpdate {
    std::optional<Picture> picture;  // show this before new_map
    std::optional<NewMap> new_map;
    std::optional<std::string> error;
    SimStatus status;  // consistent with what is handed over here
};

class SimThread {
public:
    // Starts the worker, which has no world yet: play and step do nothing.
    SimThread();
    ~SimThread();
    SimThread(const SimThread&) = delete;
    SimThread& operator=(const SimThread&) = delete;

    // Replaces the world to be stepped. Pauses, drops pending forcing changes
    // and any picture of the earlier world, and counts steps from 0.
    void adopt(World world);

    // Steps until pause. While playing, calling it again changes the settings.
    // Ignored while busy, and while an error waits for poll: the caller then does not
    // know yet that the run has stopped, and a change would start it again.
    void play(RunSettings settings);
    // Stops after the step in progress, and drops single steps not yet begun.
    void pause();
    // One more step. Ignored while playing or busy.
    void step(RunSettings settings);

    // At most this many steps a second while playing; 0 or less: no limit.
    // Single steps are not held back.
    void set_max_steps_per_second(double rate);

    // The view the pictures to come are to bring detail for, or nothing for none (see
    // DETAIL). Holds until the next call, also for other worlds; wakes nobody.
    void want_detail(std::optional<WantedDetail> wanted);

    // Changes the forcing from the next step on (see STEPPING). Throws
    // std::invalid_argument for a value that CommandQueue::push refuses.
    void set_forcing_now(CommandKind kind, double value);

    // Stops the run and makes a new map; see NEW MAPS. Ignored while busy.
    // config must pass check_config.
    void generate(Config config);
    void load(std::filesystem::path path, Config app_settings);

    // Takes whatever the worker has made since the last call.
    SimUpdate poll();

private:
    struct Job {
        std::string name;  // for error messages
        std::function<NewMap()> make;
    };

    void start_job(Job job);

    // The worker's loop and its parts. Each part is called with lock held and
    // returns with it held, releasing it while it works.
    void work();
    void make_picture(std::unique_lock<std::mutex>& lock);
    // Makes the picture's detail, if it is wanted. Without the lock held.
    void add_detail(Picture& picture);
    void make_new_map(std::unique_lock<std::mutex>& lock);
    void take_step(std::unique_lock<std::mutex>& lock);
    void stop();                     // with the lock held
    void fail(std::string message);  // with the lock held

    // Whether a step is wanted. With the lock held.
    bool stepping() const { return world_ && (playing_ || single_steps_ > 0); }

    std::mutex mutex_;
    std::condition_variable wake_;

    // Guarded by mutex_.
    bool quit_ = false;
    bool has_world_ = false;  // adopt has been called
    bool playing_ = false;
    bool waiting_ = false;  // the worker has nothing to do
    std::int64_t single_steps_ = 0;
    double max_rate_ = 0.0;
    std::optional<WantedDetail> wanted_detail_;
    RunSettings settings_;
    std::optional<World> adopted_;
    // Forcing changes no step has used yet; the step that does sets their time.
    std::vector<Command> changes_;
    std::optional<Job> job_;  // set until its map is made
    std::optional<Picture> picture_;
    std::optional<NewMap> new_map_;
    std::optional<std::string> error_;
    std::int64_t steps_ = 0;

    // The worker's alone.
    std::optional<World> world_;
    // While the world plays; a pause gives the memory back.
    std::optional<KeepBlocks> keep_;
    // The water of the world's ground as it is now, from its last picture, for
    // the next step, which uses it only while the sea stands still.
    std::shared_ptr<const GroundWater> water_;
    RunSettings stepped_with_;  // the settings of the last step made
    bool stale_ = false;        // the world has been stepped since the last picture
    double step_s_ = 0.0;       // how long the last step made took
    // When the last picture of this world was done, and how long its detail took (RARER).
    // Unset before the first.
    struct LastPicture {
        std::chrono::steady_clock::time_point made;
        double detail_s;
    };
    std::optional<LastPicture> last_picture_;
    // When the last step was begun; unset before the first.
    std::optional<std::chrono::steady_clock::time_point> step_start_;

    std::thread thread_;  // last, so that it starts when everything else exists
};

}  // namespace lm
