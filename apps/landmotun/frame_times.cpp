#include "frame_times.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <vector>

#include "core/terrain_lod.hpp"
#include "core/timer.hpp"
#include "core/view3d.hpp"
#include "detail/tile_cache.hpp"
#include "render/gl_context.hpp"
#include "render/terrain_view.hpp"
#include "view_camera.hpp"

namespace {

constexpr lm::ViewportPx picture{1920, 1200};
constexpr int warm_up_frames = 20;
constexpr int measured_frames = 100;
constexpr int most_frames_to_settle = 1000;

struct Pose {
    const char* name;
    lm::OrbitCamera camera;  // its height is worked out for each frame, as the app does
};

// Draws as the app does, with a renderer of its own, so that no tile is there at first.
class Stage {
public:
    Stage(const lm::MapRenderer& map, const lm::MapData& data, bool detail)
        : map_(map), data_(data), source_(detail_of(data)), detail_(detail),
          terrain_(LM_SHADER_DIR) {
        views_.camera_fitted = true;
        views_.mode = ViewMode::terrain_3d;
    }

    void look(const lm::OrbitCamera& camera) {
        views_.camera = camera;
        seat_target(views_, data_, detail_);
    }
    lm::OrbitCamera& camera() { return views_.camera; }

    // Draws a frame and returns the milliseconds until the GPU has finished.
    double draw() {
        update_camera(views_, data_, detail_, map_, picture);
        const auto start = std::chrono::steady_clock::now();
        views_.drawn = terrain_.draw(map_, views_.camera, picture, views_.exaggeration,
                                     detail_ ? &source_ : nullptr);
        lm::finish_drawing();
        return 1000.0 * lm::seconds_since(start);
    }
    const lm::DrawStats& drawn() const { return views_.drawn; }
    bool at_finest() const {
        return !detail_ ||
               views_.drawn.floor_level == lm::detail_finest_level(map_.extent().dx);
    }
    // Draws until the finest level is drawn, and returns the frames it took, or
    // most_frames_to_settle if it does not come.
    int settle() {
        int frames = 1;
        for (draw(); !at_finest() && frames < most_frames_to_settle; ++frames) {
            draw();
        }
        return frames;
    }

private:
    const lm::MapRenderer& map_;
    const lm::MapData& data_;
    lm::DetailSource source_;
    bool detail_;
    ViewState views_;
    lm::TerrainRenderer terrain_;
};

double median(std::vector<double>& values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

// A low camera at this distance from the ground in the middle of the map.
lm::OrbitCamera low_camera(const lm::MapExtent& extent, double distance_m) {
    const lm::WorldPoint centre = lm::map_centre(extent);
    return {.target = {centre.x, centre.y, 0.0},
            .azimuth_deg = 0.0,
            .elevation_deg = 5.0,
            .distance_m = distance_m};
}

// The cameras depend on the map's extent alone, but for their height, which
// follows the ground.
std::array<Pose, 8> poses(const lm::MapRenderer& map, const lm::MapData& data) {
    const lm::MapExtent& extent = map.extent();
    ViewState views;
    fit_camera(views, data, false, map, picture);
    const lm::OrbitCamera whole = views.camera;
    const double two_cells = std::min(2.0 * extent.dx, whole.distance_m);
    const double closest = camera_limits(views, map, picture).min_distance_m;

    const auto from_above = [&](double distance_m) {
        lm::OrbitCamera camera = low_camera(extent, distance_m);
        camera.elevation_deg = 89.0;
        return camera;
    };
    const auto diagonal = [&](double distance_m) {
        lm::OrbitCamera camera = low_camera(extent, distance_m);
        camera.target = {extent.origin_x + 0.1 * extent.nx * extent.dx,
                         extent.origin_y + 0.1 * extent.ny * extent.dx, 0.0};
        camera.azimuth_deg = 45.0;
        return camera;
    };
    lm::OrbitCamera halfway = whole;
    halfway.distance_m = std::sqrt(whole.distance_m * two_cells);
    return {{{"whole map", whole},
             {"halfway", halfway},
             {"2 cells, from above", from_above(two_cells)},
             {"2 cells, low", low_camera(extent, two_cells)},
             {"2 cells, low, diagonal", diagonal(two_cells)},
             {"closest, from above", from_above(closest)},
             {"closest, low", low_camera(extent, closest)},
             {"closest, low, diagonal", diagonal(closest)}}};
}

void measure(Stage& stage, const Pose& pose, const char* detail) {
    stage.look(pose.camera);
    const auto start = std::chrono::steady_clock::now();
    const int frames = stage.settle();
    const double seconds = lm::seconds_since(start);
    for (int frame = 0; frame < warm_up_frames; ++frame) {
        stage.draw();
    }
    std::vector<double> ms;
    for (int frame = 0; frame < measured_frames; ++frame) {
        ms.push_back(stage.draw());
    }
    const double middle = median(ms);
    const lm::DrawStats& drawn = stage.drawn();
    std::printf("%-24s %11.4g %7s %9.2f %10.2f %8d %7zu %7zu %7d %8.2f%s\n", pose.name,
                pose.camera.distance_m / 1000.0, detail, middle, ms.back(), drawn.patches,
                drawn.tiles_needed, drawn.tiles_cached, frames, seconds,
                stage.at_finest() ? "" : "  (never at the finest level)");
    std::fflush(stdout);
}

// What the tiles cost a frame, over the frames that made as many as a frame may.
void measure_tile_work(const lm::MapRenderer& map, const lm::MapData& data,
                       const lm::OrbitCamera& camera) {
    Stage stage(map, data, true);
    stage.look(camera);
    std::vector<double> ms;
    for (int frame = 0; frame < most_frames_to_settle; ++frame) {
        stage.draw();
        if (stage.drawn().tiles_made == std::size_t{lm::detail_tiles_per_frame}) {
            ms.push_back(stage.drawn().tiles_ms);
        } else if (stage.at_finest()) {
            break;
        }
    }
    if (ms.empty()) {
        std::printf("\ntile work: no frame made %d tiles\n", lm::detail_tiles_per_frame);
        return;
    }
    const double middle = median(ms);
    std::printf("\ntile work of a frame that makes %d tiles: median %.2f ms, slowest %.2f ms "
                "(%zu frames)\n",
                lm::detail_tiles_per_frame, middle, ms.back(), ms.size());
}

// Turning about the target at a steady pace.
void measure_turns(const lm::MapRenderer& map, const lm::MapData& data,
                   const lm::OrbitCamera& camera) {
    constexpr int turn_frames = 90;
    std::printf("\nturns of the closest low camera, %d frames each\n", turn_frames);
    std::printf("%-12s %14s %14s %24s\n", "deg a frame", "tiles a frame", "most", "frames above "
                "the finest");
    for (const double step_deg : {0.5, 1.0, 2.0, 4.0}) {
        Stage stage(map, data, true);
        stage.look(camera);
        stage.settle();
        for (int frame = 0; frame < warm_up_frames; ++frame) {
            stage.draw();  // the tiles outside the view
        }
        std::size_t made = 0;
        std::size_t most = 0;
        int coarser = 0;
        for (int frame = 0; frame < turn_frames; ++frame) {
            stage.camera().azimuth_deg = std::fmod(stage.camera().azimuth_deg + step_deg, 360.0);
            stage.draw();
            made += stage.drawn().tiles_made;
            most = std::max(most, stage.drawn().tiles_made);
            coarser += stage.at_finest() ? 0 : 1;
        }
        std::printf("%-12g %14.1f %14zu %24d\n", step_deg,
                    static_cast<double>(made) / turn_frames, most, coarser);
        std::fflush(stdout);
    }
}

// One notch of the wheel after another, each once the last has settled.
void measure_wheel(const lm::MapRenderer& map, const lm::MapData& data,
                   const lm::OrbitCamera& closest) {
    Stage stage(map, data, true);
    lm::OrbitCamera camera = closest;
    camera.distance_m = 40.0 * closest.distance_m;
    stage.look(camera);
    stage.settle();
    int notches = 0;
    int slowest = 0;
    double at_m = 0.0;
    while (stage.camera().distance_m > closest.distance_m) {
        stage.camera().distance_m =
            std::max(stage.camera().distance_m / 1.1, closest.distance_m);
        const int frames = stage.settle();
        ++notches;
        if (frames > slowest) {
            slowest = frames;
            at_m = stage.camera().distance_m;
        }
    }
    std::printf("\nwheel from %g m to %g m, %d notches: at most %d frames to the finest level "
                "(at %.0f m)\n",
                camera.distance_m, closest.distance_m, notches, slowest, at_m);
}

}  // namespace

int frame_times(const lm::MapRenderer& map, const lm::MapData& data) {
#ifdef NDEBUG
    const char* build = "release";
#else
    const char* build = "debug";
#endif
    std::printf("frame times of the 3D view, drawing only (no copy, panel or swap)\n");
    std::printf("GPU:     %s\n", lm::query_gl_info().renderer.c_str());
    std::printf("map:     %d x %d cells of %g m\n", map.extent().nx, map.extent().ny,
                map.extent().dx);
    std::printf("picture: %d x %d pixels\n", picture.width, picture.height);
    std::printf("build:   %s\n", build);
    std::printf("detail:  %d tiles at most, %d a frame\n", lm::detail_cache_tiles,
                lm::detail_tiles_per_frame);
    std::printf("%-24s %11s %7s %9s %10s %8s %7s %7s %7s %8s\n", "camera", "distance km",
                "detail", "median ms", "slowest ms", "patches", "needed", "cached", "frames",
                "seconds");
    std::printf("%-24s %11s %7s %9s %10s %8s %7s %7s %16s\n", "", "", "", "", "", "", "tiles",
                "tiles", "to the finest");

    lm::SceneTarget scene;
    scene.bind(picture);
    const std::array<Pose, 8> cameras = poses(map, data);
    for (const Pose& pose : cameras) {
        for (const bool detail : {false, true}) {
            Stage stage(map, data, detail);
            measure(stage, pose, detail ? "on" : "off");
        }
    }
    const lm::OrbitCamera& closest_low =
        std::ranges::find(cameras, std::string_view("closest, low"), &Pose::name)->camera;
    measure_tile_work(map, data, closest_low);
    measure_turns(map, data, closest_low);
    measure_wheel(map, data, closest_low);
    return 0;
}
