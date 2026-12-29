#include "scene_parts.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "core/units.hpp"
#include "detail/ground.hpp"
#include "detail/tile_cache.hpp"
#include "sim/geology.hpp"

namespace {

// The ground between the cells: hills of hard and soft rock, with sediment in the
// north, sea in the west and a lake, seen from 60 m to 2 km away, low and high. The
// strip is long for the last view: level -1 slides to the cells between 90 and 122
// cells from the eye, and beyond that the cells themselves are drawn.
Scene fine_scene() {
    constexpr int nx = 170;
    constexpr int ny = 47;
    const auto bowl = [](int i, int j) { return std::hypot(i - 31.0, j - 21.0); };
    Scene scene = dry_scene("finer ground", nx, ny, 100.0, [&](int i, int j) {
        const double hills = 130.0 + 90.0 * std::sin(0.35 * i) * std::cos(0.3 * j) +
                             12.0 * ((7 * i + 13 * j) % 5 - 2);
        const double coast = 22.0 * (i - 8.0) + 9.0 * std::sin(0.9 * j);
        // The lake is too shallow for DEEP WATER (detail/ground.hpp) to raise its bed, so the
        // noise moves its shore both ways.
        return std::min({hills, coast, std::max(40.0 + 14.0 * bowl(i, j), 76.5)});
    });
    lm::World world;
    world.seed = 46;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            scene.sediment(i, j) = j > 24 ? (i + 2 * j) % 5 * 0.4 * lm::sand_full_m : 0.0;
        }
    }
    put_world(scene, std::move(world));
    scene.world->geology = lm::make_geology(scene.z, 3,
                                            {.layer_thickness_m = 40.0,
                                             .hard_fraction = 0.5,
                                             .hard_k_factor = 0.3,
                                             .dip_deg = 3.0,
                                             .dip_direction_deg = 60.0,
                                             .fold_amplitude_m = 0.0,
                                             .fold_wavelength_m = 1000.0});
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (i < 12 && scene.z(i, j) < scene.fill.sea_level_m) {
                make_sea(scene, i, j);
            } else if (bowl(i, j) < 4.0 && scene.z(i, j) < 78.0) {
                make_lake(scene, i, j, 78.0);
            }
        }
    }

    scene.views = {seated_view(scene, 24.3, 12.6, 35.0, 8.0, 60.0),
                   seated_view(scene, 22.1, 33.4, 200.0, 65.0, 60.0),
                   seated_view(scene, 27.6, 21.2, 80.0, 12.0, 400.0, 2.0),
                   seated_view(scene, 11.2, 20.3, 300.0, 35.0, 700.0),
                   seated_view(scene, 30.0, 23.0, 10.0, 45.0, 2000.0),
                   seated_view(scene, 115.0, 23.0, 90.0, 35.0, 10000.0)};
    scene.needs = {Branch::land,         Branch::water,    Branch::rock,
                   Branch::sand,         Branch::fine,     Branch::fine_sliding,
                   Branch::finest,       Branch::to_cells, Branch::from_cells,
                   Branch::fine_water_beyond, Branch::fine_land_beyond};
    return scene;
}

}  // namespace

// The same, seen in flight too: low over the ground along the strip, level and looking up.
Scene flown_over_scene() {
    Scene scene = fine_scene();
    for (const double pitch_deg : {0.0, 10.0}) {
        scene.views.push_back(flying_view(scene, 30.0, 18.0, 8.0, 80.0, pitch_deg, 2.0));
    }
    return scene;
}

// The finer ground coloured by the hardness of its rock, by its sediment, or, seen at the sea's
// shore, by the drainage area, whose colour ends there where the cells are sea.
Scene coloured_fine_scene(const char* name, lm::GroundColour ground, std::vector<Branch> needs) {
    Scene scene = fine_scene();
    scene.name = name;
    scene.ground = ground;
    scene.k_factor = lm::rock_k_factor(scene.world->bedrock, scene.world->geology);
    if (ground == lm::GroundColour::area) {
        scene.views = {scene.views[3]};
    }
    scene.needs = std::move(needs);
    return scene;
}

// A river's channel and its valley's floor with gravel on it: a valley that runs east, turns
// north-east and goes on east. Seen from 60 m, from 2 km, and from 10 km, where level -1 slides
// to the cells and their gravel. The near view looks steeply down: where a river lies nearly edge
// on, far up the picture, the shader's floats put its edge up to 3 bytes off, with floors or not.
Scene floor_scene() {
    constexpr int n = 40;
    const auto valley_row = [](int i) { return std::clamp(i, 14, 26); };
    Scene scene = dry_scene("valley floor", n, n, 100.0, [&](int i, int j) {
        double lowest_m = std::numeric_limits<double>::infinity();
        for (int c = 0; c < n; ++c) {
            lowest_m = std::min(lowest_m, 30.0 + 2.0 * (n - 1 - c) +
                                              25.0 * std::hypot(c - i, valley_row(c) - j));
        }
        return lowest_m;
    });
    lm::World world;
    world.seed = 58;
    world.floor_width_m = lm::Field2D<double>(n, n, 100.0);
    for (int i = 0; i < n; ++i) {
        const int j = valley_row(i);
        scene.sediment(i, j) = lm::gravel_full_m;
        world.floor_width_m(i, j) = 120.0;
    }
    // From 4 km^2, as far as the last cell, which has that area too.
    add_river(scene, 4.0, 0, 14, 1, 0, 14);
    add_river(scene, 4.0, 14, 14, 1, 1, 12);
    add_river(scene, 4.0, 26, 26, 1, 0, 13);
    scene.area_m2(n - 1, 26) = scene.area_m2(n - 2, 26);
    put_world(scene, std::move(world));
    lm::GroundWater water;
    water.rain_m_per_yr = scene_discharge_per_m2 * lm::seconds_per_year;
    water.fill = scene.fill;
    water.routing.receiver = scene.receiver;
    water.drainage.area_m2 = scene.area_m2;
    scene.water = std::move(water);
    scene.gravel = lm::cell_gravels(detail_of(scene));
    scene.views = {seated_view(scene, 11.3, 14.2, 60.0, 45.0, 60.0),
                   seated_view(scene, 20.0, 20.0, 20.0, 45.0, 2000.0),
                   seated_view(scene, 20.0, 20.0, 40.0, 50.0, 10000.0)};
    scene.needs = {Branch::gravel, Branch::fine, Branch::fine_gravel, Branch::to_cells,
                   Branch::river};
    return scene;
}

// The same coloured by the drainage area, over which no river is drawn though they are shown.
// Beside the river the areas go evenly on the logarithm's scale from one cell to its own.
Scene coloured_floor_scene() {
    Scene scene = floor_scene();
    scene.name = "valley floor, area";
    scene.ground = lm::GroundColour::area;
    const double cell_m2 = scene.z.dx() * scene.z.dx();
    const double largest_m2 = std::ranges::max(scene.area_m2.values());
    for (int j = 0; j < scene.z.ny(); ++j) {
        for (int i = 0; i < scene.z.nx(); ++i) {
            if (scene.area_m2(i, j) < largest_m2) {
                const double share = 1.0 * (i + j) / (scene.z.nx() + scene.z.ny());
                scene.area_m2(i, j) = cell_m2 * std::pow(largest_m2 / cell_m2, share);
            }
        }
    }
    scene.needs = {Branch::on_area, Branch::fine};
    return scene;
}

// The finer ground while most of its tiles are still missing: patches are held back, and
// meet coarser ones nearer than their distance alone would let them. Seen low from 60 m,
// and from 2 km, where patches of level -1 meet the cells in full view.
Scene missing_scene() {
    Scene scene = fine_scene();
    scene.name = "tiles missing";
    scene.tiles = SceneTiles::missing;
    scene.views = {scene.views[0], scene.views[4]};
    scene.needs = {Branch::land, Branch::fine, Branch::held, Branch::held_to_cells,
                   Branch::held_corner, Branch::from_cells};
    return scene;
}

// The finer ground as a picture of a run brings it: low from 60 m, where a tile read from
// another's slot shows, and over the sea's shore.
Scene filled_scene() {
    Scene scene = fine_scene();
    scene.name = "finer ground, filled";
    scene.tiles = SceneTiles::filled;
    scene.views = {scene.views[0], scene.views[3]};
    scene.needs = {Branch::land, Branch::water, Branch::fine, Branch::finest};
    return scene;
}

// The sea at its lowest, seen from orbits and in flight.
Scene low_fine_scene() {
    Scene scene = moved_by(flown_over_scene(), -60.0);
    scene.name = "finer ground, low sea";
    return scene;
}
