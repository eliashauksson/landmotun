#include "run_times.hpp"

#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <thread>
#include <vector>

#include "controls.hpp"
#include "core/timer.hpp"
#include "frame_times.hpp"
#include "render/gl_context.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "run_controls.hpp"
#include "view_camera.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::chrono::milliseconds least_frame{16};
constexpr std::size_t most_pictures = 12;
constexpr double most_seconds = 60.0;

// The most memory the program has held so far, GiB.
double peak_memory_gib() {
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    return static_cast<double>(usage.ru_maxrss) / (1024.0 * 1024.0);  // from KiB
}

double mean(const std::vector<double>& values) {
    double sum = 0.0;
    for (const double value : values) {
        sum += value;
    }
    return values.empty() ? 0.0 : sum / static_cast<double>(values.size());
}

void measure_run(const lm::Config& settings, const lm::MapData& data, lm::ViewportPx picture,
                 const char* name, const lm::OrbitCamera& camera, bool detail) {
    ControlsState state;
    state.settings = settings;
    state.map = data;
    lm::MapRenderer map(LM_SHADER_DIR);
    lm::TerrainRenderer terrain(LM_SHADER_DIR);
    upload_map(map, state.map);
    ViewState views;
    views.mode = ViewMode::terrain_3d;
    views.camera_fitted = true;
    views.camera = camera;
    views.detail = detail;
    seat_target(views, state.map);

    state.sim.want_detail(wanted_detail(views, picture));
    state.sim.adopt(state.map.world);
    const auto start = Clock::now();
    state.run.pace_yr_per_s = 0.0;  // as fast as it can
    start_run(state);
    const PictureStats& stats = state.run.stats;
    std::vector<double> picture_ms;   // of the frames that send a picture or show it
    std::vector<double> arriving_ms;  // the same, of a picture that is not shown yet
    std::vector<double> other_ms;
    while (stats.pictures < most_pictures && lm::seconds_since(start) < most_seconds &&
           !state.status_is_error) {
        const auto frame = Clock::now();
        const std::size_t shown = stats.pictures;
        const bool arriving = state.run.arriving.has_value();
        apply_sim_update(state, map, terrain);
        update_camera(views, state.map, map, picture);
        const lm::DetailSource source = lm::detail_of(state.map);
        views.drawn = terrain.draw(map, views.camera, picture, views.exaggeration,
                                   detail ? &source : nullptr, views.look);
        state.sim.want_detail(wanted_detail(views, picture));
        lm::finish_drawing();
        const bool complete = stats.pictures > shown;
        (arriving || state.run.arriving || complete ? arriving_ms : other_ms)
            .push_back(1000.0 * lm::seconds_since(frame));
        if (complete) {
            picture_ms.insert(picture_ms.end(), arriving_ms.begin(), arriving_ms.end());
            arriving_ms.clear();
        }
        std::this_thread::sleep_until(frame + least_frame);
    }
    const double seconds = lm::seconds_since(start);
    if (picture_ms.empty() || other_ms.empty()) {
        std::printf("%-14s %6s  no picture came\n", name, detail ? "on" : "off");
        return;
    }
    const double n = static_cast<double>(stats.pictures);
    std::printf("%-14s %6s %8.2f %8.2f %9.1f %7.0f %9.1f %9.1f %7.1f %9.1f %9.1f %9.2f %9.2f\n",
                name,
                detail ? "on" : "off", static_cast<double>(state.run.status.steps) / seconds,
                n / seconds, 1000.0 * stats.detail_s / n, stats.tiles / n,
                1000.0 * stats.texels_s / n, 1000.0 * stats.upload_s / n,
                static_cast<double>(picture_ms.size()) / n, mean(picture_ms),
                *std::max_element(picture_ms.begin(), picture_ms.end()), median(other_ms),
                peak_memory_gib());
    std::fflush(stdout);
}

}  // namespace

void run_times(const lm::Config& settings, const lm::MapData& data, lm::ViewportPx picture,
               const lm::OrbitCamera& whole, const lm::OrbitCamera& closest_low) {
    std::printf("\na run, until %zu pictures or %.0f s\n", most_pictures, most_seconds);
    std::printf("%-14s %6s %8s %8s %9s %7s %9s %9s %7s %9s %9s %9s %9s\n", "camera", "detail",
                "steps", "pictures", "detail ms", "tiles", "texels ms", "upload ms", "frames",
                "mean ms", "slowest", "median ms", "peak GiB");
    std::printf("%-14s %6s %8s %8s %45s %19s %9s %9s\n", "", "", "a s", "a s",
                "a picture, mean", "a frame of it", "others", "so far");
    // The cells alone first, so that the peak memory shows what detail adds.
    for (const bool detail : {false, true}) {
        measure_run(settings, data, picture, "whole map", whole, detail);
        measure_run(settings, data, picture, "closest, low", closest_low, detail);
    }
}
