#include "session/sim_thread.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "core/parallel.hpp"
#include "core/timer.hpp"
#include "core/units.hpp"
#include "io/config.hpp"
#include "session/failure.hpp"
#include "sim/evolution.hpp"

namespace lm {
namespace {

using Clock = std::chrono::steady_clock;

// The longest wait between two limited steps, far beyond any use and well
// within what the clock's integers hold.
constexpr double longest_wait_s = 1e9;

}  // namespace

RunSettings run_settings(const Config& config) {
    return {config.boundary, config.processes(), config.time.dt_yr * seconds_per_year,
            format_config(config, resolved_config_header())};
}

SimThread::SimThread() : thread_([this] { work(); }) {}

SimThread::~SimThread() {
    {
        const std::lock_guard lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void SimThread::adopt(World world) {
    {
        const std::lock_guard lock(mutex_);
        adopted_ = std::move(world);
        has_world_ = true;
        stop();
        changes_.clear();
        picture_.reset();
        steps_ = 0;
    }
    wake_.notify_all();
}

void SimThread::play(RunSettings settings) {
    {
        const std::lock_guard lock(mutex_);
        if (!has_world_ || job_ || error_) {
            return;
        }
        settings_ = std::move(settings);
        playing_ = true;
        single_steps_ = 0;
    }
    wake_.notify_all();
}

void SimThread::pause() {
    {
        const std::lock_guard lock(mutex_);
        stop();
    }
    wake_.notify_all();
}

void SimThread::step(RunSettings settings) {
    {
        const std::lock_guard lock(mutex_);
        if (!has_world_ || playing_ || job_) {
            return;
        }
        settings_ = std::move(settings);
        ++single_steps_;
    }
    wake_.notify_all();
}

void SimThread::set_max_steps_per_second(double rate) {
    {
        const std::lock_guard lock(mutex_);
        max_rate_ = rate;
    }
    wake_.notify_all();
}

void SimThread::want_detail(std::optional<WantedDetail> wanted) {
    const std::lock_guard lock(mutex_);
    wanted_detail_ = wanted;
}

void SimThread::set_forcing_now(CommandKind kind, double value) {
    CommandQueue().push({0.0, kind, value});  // refuses a bad value here, not later
    {
        const std::lock_guard lock(mutex_);
        changes_.push_back({0.0, kind, value});
    }
    wake_.notify_all();
}

void SimThread::generate(Config config) {
    start_job({"Making the new map", [config = std::move(config)] {
                   NewMap made;
                   made.map = generate_map(config);
                   made.message = "new map ready";
                   return made;
               }});
}

void SimThread::load(std::filesystem::path path, Config app_settings) {
    start_job({"Opening the saved world",
               [path = std::move(path), settings = std::move(app_settings)] {
                   LoadedMap loaded = load_map(path, settings);
                   NewMap made;
                   made.map = std::move(loaded.map);
                   made.settings = std::move(loaded.settings);
                   made.path = path;
                   made.message = std::move(loaded.message);
                   return made;
               }});
}

void SimThread::start_job(Job job) {
    {
        const std::lock_guard lock(mutex_);
        if (job_) {
            return;
        }
        job_ = std::move(job);
        stop();
    }
    wake_.notify_all();
}

SimUpdate SimThread::poll() {
    SimUpdate update;
    {
        const std::lock_guard lock(mutex_);
        update.picture = std::exchange(picture_, std::nullopt);
        update.new_map = std::exchange(new_map_, std::nullopt);
        update.error = std::exchange(error_, std::nullopt);
        SimStatus& status = update.status;
        status.playing = playing_;
        status.busy = job_.has_value();
        status.idle =
            waiting_ && !status.playing && !status.busy && single_steps_ == 0 && !adopted_;
        status.steps = steps_;
        status.pending_changes = changes_.size();
    }
    // The picture slot is free again.
    if (update.picture) {
        wake_.notify_all();
    }
    return update;
}

void SimThread::work() {
    give_way();
    // Before this a running world gets no new picture (RARER).
    const auto picture_due = [this] {
        return last_picture_ ? last_picture_->made +
                                   std::chrono::ceil<Clock::duration>(
                                       std::chrono::duration<double>(last_picture_->detail_s))
                             : Clock::time_point();
    };
    std::unique_lock lock(mutex_);
    while (!quit_) {
        waiting_ = false;
        if (adopted_) {
            world_ = std::exchange(adopted_, std::nullopt);
            water_.reset();
            stale_ = false;
            last_picture_.reset();
            keep_.reset();  // its limit is the old world's
        } else if (job_) {
            // Before a picture of the run it stops, so that it is not kept waiting.
            make_new_map(lock);
        } else if (stale_ &&
                   (!stepping() || (!picture_ && Clock::now() >= picture_due()))) {
            make_picture(lock);
        } else if (stepping()) {
            if (single_steps_ == 0 && max_rate_ > 0.0 && step_start_) {
                const std::chrono::duration<double> wait(
                    std::min(1.0 / max_rate_, longest_wait_s));
                const auto due =
                    *step_start_ + std::chrono::duration_cast<Clock::duration>(wait);
                if (Clock::now() < due) {
                    // Pause, quit, a new rate and a picture taken wake this early.
                    const bool picture_wanted = stale_ && !picture_;
                    wake_.wait_until(lock, picture_wanted ? std::min(due, picture_due()) : due);
                    continue;
                }
            }
            take_step(lock);
        } else if (keep_) {
            lock.unlock();  // the system takes a while
            keep_.reset();
            lock.lock();
        } else {
            waiting_ = true;
            wake_.wait(lock);
        }
    }
}

void SimThread::make_picture(std::unique_lock<std::mutex>& lock) {
    stale_ = false;  // also after a failure, which would only repeat
    lock.unlock();
    Picture picture;
    auto failure = failure_of("Drawing the world", [&] {
        const auto start = Clock::now();
        if (last_picture_) {
            picture.since_last_s = seconds_since(last_picture_->made);
        }
        MapData& map = picture.map;
        map.world = *world_;
        map.elevation = map.world.elevation();
        map.config_text = stepped_with_.config_text;
        picture.copy_s = seconds_since(start);
        const auto water = Clock::now();
        hydrology_map(map, stepped_with_.boundary);
        water_ = map.water;
        picture.water_s = seconds_since(water);
        const auto texels = Clock::now();
        picture.texels = texels_of(map, true);
        picture.texels_s = seconds_since(texels);
    });
    const bool map_made = !failure;
    if (map_made) {
        failure = failure_of("Making ground between cells", [&] { add_detail(picture); });
        last_picture_ = {Clock::now(), picture.detail_s};
    }
    picture.step_s = step_s_;
    lock.lock();
    if (failure) {
        fail(*failure);
    }
    if (map_made && !adopted_) {  // else it shows a world that has been replaced
        picture.steps = steps_;
        picture_ = std::move(picture);
    }
}

void SimThread::add_detail(Picture& picture) {
    std::optional<WantedDetail> wanted;
    {
        const std::lock_guard lock(mutex_);
        if (!adopted_ && !quit_) {  // else nobody will see the picture
            wanted = wanted_detail_;
        }
    }
    if (!wanted) {
        return;
    }
    const auto start = Clock::now();
    const MapData& map = picture.map;
    const DetailSource source = detail_of(map);
    DetailCamera& seen = wanted->seen;
    seen.camera = lifted(seen.camera, source, wanted->near_level, seen.exaggeration);
    PictureDetail detail;
    std::vector<DetailFrame::Made> tiles = detail.cache.fill(
        source, detail_view(seen.camera, seen.viewport, seen.exaggeration,
                            map_extent(map.elevation), height_range(map.elevation),
                            map.water->fill.sea_level_m));
    detail.tiles = tiles.size();
    detail.texels = tile_texels(std::move(tiles));
    picture.detail = std::move(detail);
    picture.detail_s = seconds_since(start);
}

void SimThread::make_new_map(std::unique_lock<std::mutex>& lock) {
    const Job job = std::move(*job_);  // job_ stays set, so that the caller sees busy
    lock.unlock();
    // Let go while the new map is made: what was kept between steps, and the water, whose
    // memory is freed if no picture holds it too. After a failure the next step computes it
    // again.
    keep_.reset();
    water_.reset();
    NewMap made;
    const auto failure = failure_of(job.name, [&] {
        made = job.make();
        made.texels = texels_of(made.map, false);
        made.world = made.map.world;
    });
    lock.lock();
    job_.reset();
    if (failure) {
        fail(*failure);
    } else {
        new_map_ = std::move(made);
    }
}

void SimThread::take_step(std::unique_lock<std::mutex>& lock) {
    if (single_steps_ > 0) {
        --single_steps_;
    } else if (!keep_) {
        keep_.emplace(most_kept_bytes(world_->bedrock.size()));
    }
    RunSettings settings;
    std::vector<Command> changes;
    std::optional<std::string> failure = failure_of("Step", [&] {
        settings = settings_;
        changes = changes_;
    });
    lock.unlock();
    bool stepped = false;
    if (!failure) {
        // lm::run applies the changes before a step that may be refused.
        const Forcing forcing = world_->forcing;
        step_start_ = Clock::now();
        failure = failure_of("Step", [&] {
            CommandQueue commands;
            for (Command change : changes) {
                change.time_s = world_->time_s;
                commands.push(change);
            }
            const RunResult result = run(*world_, commands, settings.boundary,
                                         settings.processes, settings.dt_s, 1, water_.get());
            // The ground has changed. After a refused step it has not, and the
            // water stays for the next.
            water_.reset();
            stepped = true;
            if (!result.rock_balances()) {
                throw std::runtime_error("the rock ledger does not balance");
            }
        });
        if (stepped) {
            step_s_ = seconds_since(*step_start_);
            stepped_with_ = std::move(settings);
            stale_ = true;
        } else {
            world_->forcing = forcing;
        }
    }
    lock.lock();
    // A world adopted meanwhile has its own count and changes.
    if (stepped && !adopted_) {
        ++steps_;
        changes_.erase(changes_.begin(),
                       changes_.begin() + static_cast<std::ptrdiff_t>(changes.size()));
    }
    if (failure) {
        fail(*failure);
    }
}

void SimThread::stop() {
    playing_ = false;
    single_steps_ = 0;
}

void SimThread::fail(std::string message) {
    error_ = std::move(message);
    stop();
}

}  // namespace lm
