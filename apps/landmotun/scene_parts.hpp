// What the scenes of shading_scenes.hpp are built from, and those of the finer ground, which
// have a file of their own (shading_fine_scenes.cpp).
#pragma once

#include <cstdint>
#include <vector>

#include "shading_scenes.hpp"

// Cells of every scene but the mesh's, along each side.
inline constexpr int side = 48;

// A dry scene of nx x ny cells whose ground is height(i, j). No cell drains.
template <typename Height>
Scene dry_scene(const char* name, int nx, int ny, double dx, Height height) {
    Scene scene;
    scene.name = name;
    scene.z = lm::Field2D<double>(nx, ny, dx);
    scene.sediment = lm::Field2D<double>(nx, ny, dx);
    scene.gravel = lm::Field2D<double>(nx, ny, dx);
    scene.area_m2 = lm::Field2D<double>(nx, ny, dx, 0.0, 0.0, 1.0);
    scene.receiver = lm::Field2D<std::uint32_t>(nx, ny, dx);
    scene.fill.lake_depth = lm::Field2D<double>(nx, ny, dx);
    scene.fill.sea = lm::Field2D<std::uint8_t>(nx, ny, dx);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            scene.z(i, j) = height(i, j);
            scene.receiver(i, j) = static_cast<std::uint32_t>(scene.z.index(i, j));
        }
    }
    return scene;
}

void make_sea(Scene& scene, int i, int j);

// A lake shallower than lm::min_drawn_depth_m is drawn as dry, by the renderer and
// by the CPU's picture alike (SHALLOW LAKES, core/view3d.hpp); the drawn-level scene
// has one.
void make_lake(Scene& scene, int i, int j, double level_m);

// A river of `cells` pieces from (i, j), each going (di, dj), with this discharge. One that
// ends where another starts goes on in it.
void add_river(Scene& scene, double discharge_m3_s, int i, int j, int di, int dj, int cells);

// Puts a world under the scene's ground and sediment. The ground becomes the world's own sum of
// its bedrock and sediment, which rounding can make differ.
void put_world(Scene& scene, lm::World world);

// A view of the point above cell (i, j) at height_m (true metres).
SceneView view_of(const Scene& scene, double i, double j, double height_m, double azimuth_deg,
                  double elevation_deg, double distance_m, double exaggeration = 1.0);

// The same of the finest ground of a scene with a world, and the eye clear of it, as in the app.
SceneView seated_view(const Scene& scene, double i, double j, double azimuth_deg,
                      double elevation_deg, double distance_m, double exaggeration = 1.0);

// A view of the free camera, as in flight, from this drawn height over the finest ground at (i, j)
// of a scene with a world.
SceneView flying_view(const Scene& scene, double i, double j, double over_ground_m,
                      double heading_deg, double pitch_deg, double exaggeration);

// The scenes of the finer ground. What each is for is said at its function.
Scene flown_over_scene();
Scene coloured_fine_scene(const char* name, lm::GroundColour ground, std::vector<Branch> needs);
Scene floor_scene();
Scene coloured_floor_scene();
Scene missing_scene();
Scene filled_scene();
Scene low_fine_scene();
