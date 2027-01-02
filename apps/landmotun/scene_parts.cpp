#include "scene_parts.hpp"

#include <utility>

#include "detail/ground.hpp"
#include "detail/tile_cache.hpp"

void make_sea(Scene& scene, int i, int j) {
    scene.fill.sea(i, j) = 1;
}

void make_lake(Scene& scene, int i, int j, double level_m) {
    scene.fill.lake_depth(i, j) = level_m - scene.z(i, j);
}

void add_river(Scene& scene, double discharge_m3_s, int i, int j, int di, int dj, int cells) {
    for (int k = 0; k < cells; ++k, i += di, j += dj) {
        scene.area_m2(i, j) = discharge_m3_s / scene_discharge_per_m2;
        scene.receiver(i, j) = static_cast<std::uint32_t>(scene.z.index(i + di, j + dj));
    }
    scene.rivers = true;
}

void put_world(Scene& scene, lm::World world) {
    world.sediment = scene.sediment;
    world.bedrock = scene.z;
    for (std::size_t k = 0; k < scene.z.size(); ++k) {
        world.bedrock.values()[k] -= world.sediment.values()[k];
    }
    scene.z = world.elevation();
    scene.world = std::move(world);
}

SceneView view_of(const Scene& scene, double i, double j, double height_m, double azimuth_deg,
                  double elevation_deg, double distance_m, double exaggeration) {
    SceneView view;
    view.camera.target = {(i + 0.5) * scene.z.dx(), (j + 0.5) * scene.z.dx(),
                          height_m * exaggeration};
    view.camera.azimuth_deg = azimuth_deg;
    view.camera.elevation_deg = elevation_deg;
    view.camera.distance_m = distance_m;
    view.exaggeration = exaggeration;
    return view;
}

SceneView seated_view(const Scene& scene, double i, double j, double azimuth_deg,
                      double elevation_deg, double distance_m, double exaggeration) {
    const lm::DetailSource source = detail_of(scene);
    const int finest = lm::detail_finest_level(scene.z.dx());
    SceneView view =
        view_of(scene, i, j, 0.0, azimuth_deg, elevation_deg, distance_m, exaggeration);
    lm::vec3& target = view.camera.target;
    target.z = exaggeration * lm::drawn_level_at(source, finest, {target.x, target.y});
    view.camera = lm::lifted(view.camera, source, finest, exaggeration);
    return view;
}

SceneView flying_view(const Scene& scene, double i, double j, double over_ground_m,
                      double heading_deg, double pitch_deg, double exaggeration) {
    const lm::WorldPoint place{(i + 0.5) * scene.z.dx(), (j + 0.5) * scene.z.dx()};
    const double ground_m = lm::drawn_level_at(
        detail_of(scene), lm::detail_finest_level(scene.z.dx()), place);
    SceneView view;
    view.free = {.eye = {place.x, place.y, exaggeration * ground_m + over_ground_m},
                 .axes = lm::level_axes(heading_deg, pitch_deg)};
    view.exaggeration = exaggeration;
    return view;
}

lm::DetailSource detail_of(const Scene& scene) {
    return scene.water ? lm::detail_source(*scene.world, scene.z, *scene.water)
                       : lm::detail_source(*scene.world, scene.z, scene.fill);
}

lm::MapTexels texels_of(const Scene& scene) {
    return lm::map_texels(scene.z, scene.fill, scene.area_m2, scene.receiver, scene.uplift_factor,
                          scene.sediment, scene.k_factor, scene_discharge_per_m2, scene.gravel,
                          scene.colours_from_m);
}

Scene moved_by(Scene scene, double metres) {
    scene.fill.sea_level_m += metres;
    scene.colours_from_m += metres;
    if (scene.water) {
        scene.water->fill.sea_level_m += metres;
    }
    if (scene.world) {
        for (double& z : scene.world->bedrock.values()) {
            z += metres;
        }
        for (double& offset : scene.world->geology.offset_m.values()) {
            offset -= metres;
        }
        scene.z = scene.world->elevation();
    } else {
        for (double& z : scene.z.values()) {
            z += metres;
        }
    }
    for (SceneView& view : scene.views) {
        view.camera.target.z += metres * view.exaggeration;
        if (view.free) {
            view.free->eye.z += metres * view.exaggeration;
        }
    }
    return scene;
}
