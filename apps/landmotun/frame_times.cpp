#include "frame_times.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/flight.hpp"
#include "core/math.hpp"
#include "core/terrain_lod.hpp"
#include "core/timer.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile_cache.hpp"
#include "render/gl_context.hpp"
#include "render/terrain_view.hpp"
#include "run_times.hpp"
#include "view_camera.hpp"
#include "view_input.hpp"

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
    Stage(const lm::MapRenderer& map, const lm::MapData& data, bool detail,
          int tiles_per_frame, lm::Look look = lm::Look::scenic)
        : map_(map), data_(data), source_(lm::detail_of(data)),
          terrain_(LM_SHADER_DIR, tiles_per_frame) {
        views_.camera_fitted = true;
        views_.mode = ViewMode::terrain_3d;
        views_.detail = detail;
        views_.look = look;
    }

    void look(const lm::OrbitCamera& camera) {
        views_.camera = camera;
        seat_target(views_, data_);
    }
    // From here on in flight. The plane itself: show_plane.
    void look(const lm::FreeCamera& camera) {
        views_.flight.phase = FlightPhase::flying;
        views_.flight.camera = camera;
    }
    // The drawn height of the finest ground there is at a place.
    double ground(lm::WorldPoint place) const {
        const int finest = lm::detail_finest_level(data_.elevation.dx());
        return views_.exaggeration * lm::drawn_level_at(source_, finest, place);
    }
    // Behind the plane, or where it will be, over the ground as the app has it.
    lm::FreeCamera seated(lm::FreeCamera camera) const {
        camera.eye.z += lm::eye_lift(camera, ground({camera.eye.x, camera.eye.y}));
        return camera;
    }
    double exaggeration() const { return views_.exaggeration; }
    lm::OrbitCamera& camera() { return views_.camera; }

    // Draws a frame, with tiles for the eye ahead too if there is one, and returns the
    // milliseconds until the GPU has finished.
    double draw(const lm::EyeView* ahead = nullptr) {
        update_camera(views_, data_, map_, picture);
        const lm::EyeView eye = shown_eye(views_);
        const auto start = std::chrono::steady_clock::now();
        views_.drawn = terrain_.draw(map_, eye, picture, views_.exaggeration,
                                     views_.detail ? &source_ : nullptr, views_.look, ahead);
        if (plane_ != nullptr) {
            plane_->draw_smooth(edges_, plane_place_, eye, picture, views_.exaggeration,
                                map_.sea_level_m());
        }
        lm::finish_drawing();
        return 1000.0 * lm::seconds_since(start);
    }
    // From now on every frame has the plane too, here.
    void show_plane(const lm::ModelRenderer& plane, const lm::ModelPlace& place) {
        plane_ = &plane;
        plane_place_ = place;
    }
    const lm::DrawStats& drawn() const { return views_.drawn; }
    bool settled() const { return views_.drawn.detail.settled(); }
    // Draws until no tile is missing, and returns the frames it took, or
    // most_frames_to_settle if that does not come.
    int settle() {
        int frames = 1;
        for (draw(); !settled() && frames < most_frames_to_settle; ++frames) {
            draw();
        }
        return frames;
    }

private:
    const lm::MapRenderer& map_;
    const lm::MapData& data_;
    lm::DetailSource source_;
    ViewState views_;
    lm::TerrainRenderer terrain_;
    lm::SmoothEdges edges_;
    const lm::ModelRenderer* plane_ = nullptr;
    lm::ModelPlace plane_place_;
};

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
    views.detail = false;
    fit_camera(views, data, map, picture);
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

void measure(Stage& stage, const Pose& pose, const char* look, const char* detail) {
    stage.look(pose.camera);
    const auto start = std::chrono::steady_clock::now();
    const int frames = stage.settle();
    const double seconds = lm::seconds_since(start);
    for (int frame = 0; frame < warm_up_frames; ++frame) {
        stage.draw();
    }
    std::vector<double> ms;
    std::vector<double> tiles_ms;
    for (int frame = 0; frame < measured_frames; ++frame) {
        ms.push_back(stage.draw());
        tiles_ms.push_back(stage.drawn().tiles_ms);
    }
    const double middle = median(ms);
    const lm::DrawStats& drawn = stage.drawn();
    std::printf("%-24s %11.4g %9s %7s %9.2f %10.2f %8.2f %8d %7zu %7zu %7d %8.2f%s\n", pose.name,
                pose.camera.distance_m / 1000.0, look, detail, middle, ms.back(), median(tiles_ms),
                drawn.patches, drawn.detail.needed, drawn.tiles_cached, frames, seconds,
                stage.settled() ? "" : "  (never settled)");
    std::fflush(stdout);
}

// What the tiles cost a frame, over the frames that made as many as a frame may, after a
// jump to this camera.
void measure_tile_work(const lm::MapRenderer& map, const lm::MapData& data,
                       const lm::OrbitCamera& camera, int tiles_per_frame) {
    Stage stage(map, data, true, tiles_per_frame);
    stage.look(camera);
    std::vector<double> ms;
    int frames = 0;
    do {
        stage.draw();
        ++frames;
        if (stage.drawn().detail.made == static_cast<std::size_t>(tiles_per_frame)) {
            ms.push_back(stage.drawn().tiles_ms);
        }
    } while (!stage.settled() && frames < most_frames_to_settle);
    if (ms.empty()) {
        std::printf("tile work: no frame made %d tiles\n", tiles_per_frame);
        return;
    }
    const double middle = median(ms);
    std::printf("tile work of a frame that makes %d tiles: median %.2f ms, slowest %.2f ms "
                "(%zu frames); settled after %d frames\n",
                tiles_per_frame, middle, ms.back(), ms.size(), frames);
}

// How much of the picture was drawn coarser than wanted, over the frames of a movement.
// In patches, not pixels: one at the end of its level's range is 64 to 128 pixels wide
// seen face on, and lower at a low angle.
class Coarseness {
public:
    void add(const lm::DetailStats& drawn) {
        ++frames_;
        made_ += static_cast<double>(drawn.made);
        const double share = drawn.wanted == 0
                                 ? 0.0
                                 : 100.0 * static_cast<double>(drawn.coarser_patches) /
                                       static_cast<double>(drawn.wanted);
        shares_ += share;
        worst_share_ = std::max(worst_share_, share);
        patches_ += static_cast<double>(drawn.coarser_patches);
        levels_ += static_cast<double>(drawn.coarser_levels);
        most_levels_ = std::max(most_levels_, drawn.coarsest_by);
        coarser_frames_ += drawn.coarser_patches > 0 ? 1 : 0;
    }
    static void print_heading(const char* more = "") {
        std::printf("%-16s %13s %11s %12s %12s %12s %14s%s\n", "movement", "tiles a frame",
                    "coarser, %", "worst frame", "levels, mean", "levels, most",
                    "coarser frames", more);
    }
    // A line under the heading; more follows in it.
    void print(const std::string& movement, const std::string& more = "") const {
        std::printf("%-16s %13.1f %11.2f %12.2f %12.2f %12d %7d of %3d%s\n", movement.c_str(),
                    made_ / frames_, shares_ / frames_, worst_share_,
                    patches_ > 0.0 ? levels_ / patches_ : 0.0, most_levels_, coarser_frames_,
                    frames_, more.c_str());
        std::fflush(stdout);
    }

private:
    int frames_ = 0;
    double made_ = 0.0;
    double shares_ = 0.0;  // per cent, added up
    double worst_share_ = 0.0;
    double patches_ = 0.0;  // drawn coarser
    double levels_ = 0.0;   // by so many in all
    int most_levels_ = 0;
    int coarser_frames_ = 0;
};

// Settles on a camera, and the tiles outside the view.
template <typename Camera>
void settle_around(Stage& stage, const Camera& camera) {
    stage.look(camera);
    stage.settle();
    for (int frame = 0; frame < warm_up_frames; ++frame) {
        stage.draw();
    }
}

// Turning about the target at a steady pace.
void measure_turns(const lm::MapRenderer& map, const lm::MapData& data,
                   const lm::OrbitCamera& camera, int tiles_per_frame) {
    constexpr int turn_frames = 90;
    for (const double step_deg : {0.5, 1.0, 2.0, 4.0}) {
        Stage stage(map, data, true, tiles_per_frame);
        settle_around(stage, camera);
        Coarseness coarseness;
        for (int frame = 0; frame < turn_frames; ++frame) {
            stage.camera().azimuth_deg = std::fmod(stage.camera().azimuth_deg + step_deg, 360.0);
            stage.draw();
            coarseness.add(stage.drawn().detail);
        }
        char movement[32];
        std::snprintf(movement, sizeof movement, "turn, %g deg", step_deg);
        coarseness.print(movement);
    }
}

// One step of the wheel, no closer than this camera. It zooms to the middle of the screen; the
// app zooms to the spot under the mouse, and to the middle only over the sky.
void turn_wheel(Stage& stage, const lm::OrbitCamera& closest) {
    lm::zoom_orbit(stage.camera(), {closest.distance_m, stage.camera().distance_m},
                   wheel_zoom_ratio);
}

// Coming closer by one notch of the wheel every second frame, without waiting.
void measure_zoom(const lm::MapRenderer& map, const lm::MapData& data,
                  const lm::OrbitCamera& closest, int tiles_per_frame) {
    Stage stage(map, data, true, tiles_per_frame);
    lm::OrbitCamera camera = closest;
    camera.distance_m = 80.0 * closest.distance_m;
    settle_around(stage, camera);
    Coarseness coarseness;
    while (stage.camera().distance_m > closest.distance_m) {
        turn_wheel(stage, closest);
        for (int frame = 0; frame < 2; ++frame) {
            stage.draw();
            coarseness.add(stage.drawn().detail);
        }
    }
    coarseness.print("zoom");
}

// One notch of the wheel after another, each once the last has settled.
void measure_wheel(const lm::MapRenderer& map, const lm::MapData& data,
                   const lm::OrbitCamera& closest, int tiles_per_frame) {
    Stage stage(map, data, true, tiles_per_frame);
    lm::OrbitCamera camera = closest;
    camera.distance_m = 40.0 * closest.distance_m;
    stage.look(camera);
    stage.settle();
    int notches = 0;
    int slowest = 0;
    double at_m = 0.0;
    while (stage.camera().distance_m > closest.distance_m) {
        turn_wheel(stage, closest);
        const int frames = stage.settle();
        ++notches;
        if (frames > slowest) {
            slowest = frames;
            at_m = stage.camera().distance_m;
        }
    }
    std::printf("wheel from %g m to %g m, %d notches: at most %d frames to settle after a notch "
                "(at %.0f m)\n",
                camera.distance_m, closest.distance_m, notches, slowest, at_m);
}

// A movement of the free camera over the land, at a steady speed and turn.
struct Way {
    const char* name;
    double speed_m_s;
    double turn_deg_s;
    bool nose_swings;
};
// 61 m/s is the plane's cruising speed, 120 m/s that of a long dive, 16.4 degrees a second its
// turn at full bank and motor, and the nose swings as far as it dives and climbs, seen at heights
// 2x (docs/plans/s49c-plan.md).
constexpr std::array<Way, 4> ways = {{{"61 m/s straight", 61.0, 0.0, false},
                                      {"61 m/s turning", 61.0, 16.4, false},
                                      {"61 m/s swinging", 61.0, 0.0, true},
                                      {"120 m/s straight", 120.0, 0.0, false}}};

struct OnWay {
    lm::WorldPoint place;
    double heading_deg = 0.0;
};

OnWay moved_on(const OnWay& at, const Way& way, double seconds) {
    const double turn_deg = seconds * way.turn_deg_s;
    const double heading = (at.heading_deg + 0.5 * turn_deg) * lm::radians_per_degree;
    const double metres = seconds * way.speed_m_s;
    return {.place = {at.place.x + metres * std::sin(heading),
                      at.place.y + metres * std::cos(heading)},
            .heading_deg = at.heading_deg + turn_deg};
}

// Over the highest ground of the next 600 m of the way.
lm::FreeCamera camera_on(const Stage& stage, const OnWay& at, const Way& way, double seconds) {
    constexpr double over_ground_m = 100.0;
    constexpr double ahead_m = 600.0;
    constexpr double step_m = 10.0;
    double highest = stage.ground(at.place);
    OnWay ahead = at;
    for (double metres = step_m; metres <= ahead_m; metres += step_m) {
        ahead = moved_on(ahead, way, step_m / way.speed_m_s);
        highest = std::max(highest, stage.ground(ahead.place));
    }
    // From -59 to 43 degrees in 3 s, and back.
    const double pitch_deg =
        way.nose_swings ? -8.0 + 51.0 * std::sin(std::numbers::pi * seconds / 3.0) : 0.0;
    return {.eye = {at.place.x, at.place.y, highest + over_ground_m},
            .axes = lm::level_axes(at.heading_deg, pitch_deg)};
}

constexpr double flight_frames_per_s = 30.0;

// Where the eye is in a frame, and where it will be lm::reserve_ahead_s later.
struct Eyes {
    lm::FreeCamera now;
    lm::FreeCamera ahead;
};

// Prints a row for a flight of so many frames, from 1 on, after the tiles of its start.
void measure_frames(Stage& stage, const char* name, const lm::FreeCamera& start, int frames,
                    const std::function<Eyes(int frame)>& eyes) {
    settle_around(stage, start);
    Coarseness coarseness;
    std::vector<double> ms;
    for (int frame = 1; frame <= frames; ++frame) {
        const Eyes at = eyes(frame);
        stage.look(at.now);
        const lm::EyeView ahead(at.ahead);
        ms.push_back(stage.draw(&ahead));
        coarseness.add(stage.drawn().detail);
    }
    const double middle = median(ms);
    // 95 % of the frames took no longer.
    const double most = ms[(95 * ms.size() + 99) / 100 - 1];
    char more[64];
    std::snprintf(more, sizeof more, " %10.2f %10.2f %10.2f", middle, most, ms.back());
    coarseness.print(name, more);
}

// A flight by the rules of core/flight.hpp, from the middle of the map.
struct Flown {
    const char* name;
    const lm::PlaneKind* kind;
    double over_ground_m;
    double motor;
    double roll_until_s;  // D held
    double pull_from_s;   // S held
    double push_from_s;   // W held
    double seconds;
};
constexpr double never_s = 1e9;
constexpr std::array<Flown, 5> flown = {
    {{"loop", &lm::small_plane, 300.0, 1.0, 0.0, 0.0, never_s, 14.0},
     {"roll, pull", &lm::small_plane, 700.0, 0.3, 2.4, 2.4, never_s, 14.0},
     {"jet, level", &lm::jet_plane, 300.0, 1.0, 0.0, never_s, never_s, 14.0},
     {"jet, loop", &lm::jet_plane, 1500.0, 1.0, 0.0, 0.0, never_s, 16.0},
     {"jet, W loop", &lm::jet_plane, 1500.0, 0.5, 0.0, never_s, 0.0, 18.0}}};

void measure_flight(const lm::MapRenderer& map, const lm::MapData& data,
                    const PlaneModels& planes) {
    constexpr int way_frames = 300;
    constexpr double heading_deg = 35.0;
    const lm::WorldPoint middle = lm::map_centre(map.extent());
    std::printf("\nin flight, %d tiles a frame, frames of 1/%g s\n", lm::detail_tiles_per_frame,
                flight_frames_per_s);
    char more[64];
    std::snprintf(more, sizeof more, " %10s %10s %10s", "median ms", "95 % ms", "slowest ms");
    Coarseness::print_heading(more);
    for (const Way& way : ways) {
        Stage stage(map, data, true, lm::detail_tiles_per_frame);
        OnWay at{.place = middle, .heading_deg = heading_deg};
        const auto show_ahead_of = [&](const lm::FreeCamera& camera) {
            const lm::vec3 ahead = camera.eye + lm::eye_behind_m * camera.axes.forward -
                                   lm::eye_over_line_m * camera.axes.up;
            stage.show_plane(planes.small_plane, {.at = ahead, .axes = camera.axes});
            return camera;
        };
        measure_frames(stage, way.name, show_ahead_of(camera_on(stage, at, way, 0.0)), way_frames,
                       [&](int frame) -> Eyes {
                           const double seconds = frame / flight_frames_per_s;
                           at = moved_on(at, way, 1.0 / flight_frames_per_s);
                           return {.now = show_ahead_of(camera_on(stage, at, way, seconds)),
                                   .ahead = camera_on(stage, moved_on(at, way, lm::reserve_ahead_s),
                                                      way, seconds + lm::reserve_ahead_s)};
                       });
    }
    for (const Flown& flight : flown) {
        Stage stage(map, data, true, lm::detail_tiles_per_frame);
        const double heights = stage.exaggeration();
        lm::Flight plane = lm::start_flight(
            {middle.x, middle.y, stage.ground(middle) / heights + flight.over_ground_m},
            heading_deg * lm::radians_per_degree, *flight.kind);
        plane.motor = flight.motor;
        stage.show_plane(planes.of(*flight.kind), lm::plane_place(plane, heights, 0.0));
        measure_frames(
            stage, flight.name, stage.seated(lm::chase_camera(plane, heights)),
            static_cast<int>(std::lround(flight.seconds * flight_frames_per_s)),
            [&](int frame) -> Eyes {
                const double seconds = (frame - 1) / flight_frames_per_s + 1e-6;
                const lm::HeldKeys keys{.right = seconds < flight.roll_until_s,
                                        .down = seconds > flight.push_from_s,
                                        .up = seconds > flight.pull_from_s};
                lm::fly(plane, keys, 1.0 / flight_frames_per_s,
                        [](lm::WorldPoint) { return std::nullopt; });
                stage.show_plane(planes.of(*flight.kind), lm::plane_place(plane, heights, 0.0));
                return {.now = stage.seated(lm::chase_camera(plane, heights)),
                        .ahead = stage.seated(lm::camera_ahead(plane, keys, heights))};
            });
    }
}

}  // namespace

double median(std::vector<double>& values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

int frame_times(const lm::MapRenderer& map, const lm::MapData& data,
                const lm::Config& settings, const PlaneModels& planes) {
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
    std::printf("detail:  %d tiles at most, %d a frame unless said\n", lm::detail_cache_tiles,
                lm::detail_tiles_per_frame);
    std::printf("%-24s %11s %9s %7s %9s %10s %8s %8s %7s %7s %7s %8s\n", "camera",
                "distance km", "look", "detail", "median ms", "slowest ms", "tiles ms", "patches",
                "needed", "cached", "frames", "seconds");
    std::printf("%-24s %11s %9s %7s %9s %10s %8s %8s %7s %7s %16s\n", "", "", "", "", "", "", "", "",
                "tiles", "tiles", "to settle");

    lm::SceneTarget scene;
    scene.bind(picture);
    const std::array<Pose, 8> cameras = poses(map, data);
    for (const Pose& pose : cameras) {
        for (const lm::Look look : {lm::Look::accurate, lm::Look::scenic}) {
            for (const bool detail : {false, true}) {
                Stage stage(map, data, detail, lm::detail_tiles_per_frame, look);
                measure(stage, pose, lm::look_name(look), detail ? "on" : "off");
            }
        }
    }
    const auto named = [&](std::string_view name) -> const lm::OrbitCamera& {
        return std::ranges::find(cameras, name, &Pose::name)->camera;
    };
    const lm::OrbitCamera& closest_low = named("closest, low");
    for (const int tiles_per_frame : {16, 32, 48}) {
        std::printf("\nclosest low camera, %d tiles a frame\n", tiles_per_frame);
        measure_tile_work(map, data, closest_low, tiles_per_frame);
        Coarseness::print_heading();
        measure_turns(map, data, closest_low, tiles_per_frame);
        measure_zoom(map, data, closest_low, tiles_per_frame);
        measure_wheel(map, data, closest_low, tiles_per_frame);
    }
    measure_flight(map, data, planes);
    run_times(settings, data, picture, named("whole map"), closest_low);
    return 0;
}
