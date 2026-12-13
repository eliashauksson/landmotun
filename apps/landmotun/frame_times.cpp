#include "frame_times.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "controls.hpp"
#include "core/terrain_lod.hpp"
#include "core/timer.hpp"
#include "core/view3d.hpp"
#include "render/gl_context.hpp"

namespace {

constexpr lm::ViewportPx picture{1920, 1200};
constexpr int warm_up_frames = 20;
constexpr int measured_frames = 100;

struct Pose {
    const char* name;
    lm::OrbitCamera camera;
};

// The height to lift a camera by so that its eye stands clear of the ground: a
// tenth of a cell above the highest cell within 4 cells of it, which no mesh of
// that stride or finer rises above. From the cells, not the mesh, so that two
// versions of the renderer are given the same camera.
double lift_clear(const lm::OrbitCamera& camera, const lm::MapExtent& extent,
                  const lm::Field2D<double>& surface, double exaggeration) {
    constexpr int reach = 4;
    const lm::vec3 eye = lm::eye_position(camera);
    const lm::CellIndex under = lm::anchor_cell(extent, {eye.x, eye.y});
    double highest = 0.0;  // the sea is drawn at 0
    for (int j = std::max(under.j - reach, 0); j <= std::min(under.j + reach, extent.ny - 1);
         ++j) {
        for (int i = std::max(under.i - reach, 0); i <= std::min(under.i + reach, extent.nx - 1);
             ++i) {
            highest = std::max(highest, lm::shown_height(surface(i, j), exaggeration));
        }
    }
    return std::max(highest + 0.1 * extent.dx - eye.z, 0.0);
}

// The cameras depend on the map's extent alone, but for their height, which
// follows the ground.
std::array<Pose, 5> poses(const lm::MapRenderer& map, const lm::Field2D<double>& surface) {
    const lm::MapExtent& extent = map.extent();
    ViewState views;
    fit_camera(views, surface, map, picture);
    const lm::OrbitCamera whole = views.camera;
    const double closest = camera_limits(views, map, picture).min_distance_m;

    const auto close_to = [&](double across, double up, double azimuth_deg,
                              double elevation_deg) {
        views.camera = {.target = {extent.origin_x + across * extent.nx * extent.dx,
                                   extent.origin_y + up * extent.ny * extent.dx, 0.0},
                        .azimuth_deg = azimuth_deg,
                        .elevation_deg = elevation_deg,
                        .distance_m = closest};
        seat_target(views, surface, extent);
        views.camera.target.z = lm::shown_height(views.target_level_m, views.exaggeration);
        views.camera.target.z += lift_clear(views.camera, extent, surface, views.exaggeration);
        return views.camera;
    };
    lm::OrbitCamera halfway = whole;
    halfway.distance_m = std::sqrt(whole.distance_m * closest);
    return {{{"whole map", whole},
             {"halfway", halfway},
             {"closest, from above", close_to(0.5, 0.5, 0.0, 89.0)},
             {"closest, low", close_to(0.5, 0.5, 0.0, 5.0)},
             {"closest, low, diagonal", close_to(0.1, 0.1, 45.0, 5.0)}}};
}

}  // namespace

int frame_times(const lm::MapRenderer& map, const lm::TerrainRenderer& terrain,
                const lm::MapData& data) {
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
    std::printf("%-24s %12s %12s %12s %12s %12s\n", "camera", "distance km", "median ms",
                "slowest ms", "patches", "triangles");

    const double exaggeration = ViewState{}.exaggeration;
    lm::SceneTarget scene;
    scene.bind(picture);
    for (const Pose& pose : poses(map, data.water->fill.filled)) {
        std::vector<double> ms;
        int patches = 0;
        for (int frame = -warm_up_frames; frame < measured_frames; ++frame) {
            const auto start = std::chrono::steady_clock::now();
            patches = terrain.draw(map, pose.camera, picture, exaggeration);
            lm::finish_drawing();
            if (frame >= 0) {
                ms.push_back(1000.0 * lm::seconds_since(start));
            }
        }
        std::sort(ms.begin(), ms.end());
        std::printf("%-24s %12.4g %12.2f %12.2f %12d %12d\n", pose.name,
                    pose.camera.distance_m / 1000.0, ms[ms.size() / 2], ms.back(),
                    patches, patches * 2 * lm::patch_quads * lm::patch_quads);
        std::fflush(stdout);
    }
    return 0;
}
