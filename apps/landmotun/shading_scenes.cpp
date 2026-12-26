#include "shading_scenes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "core/units.hpp"
#include "detail/ground.hpp"
#include "detail/tile_cache.hpp"
#include "sim/geology.hpp"

namespace {

// Cells of every scene but the mesh's, along each side.
constexpr int side = 48;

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

void make_sea(Scene& scene, int i, int j) {
    scene.fill.sea(i, j) = 1;
}

// A lake shallower than lm::min_drawn_depth_m is drawn as dry, by the renderer and
// by the CPU's picture alike (SHALLOW LAKES, core/view3d.hpp); the drawn-level scene
// has one.
void make_lake(Scene& scene, int i, int j, double level_m) {
    scene.fill.lake_depth(i, j) = level_m - scene.z(i, j);
}

// A river of `cells` pieces from (i, j), each going (di, dj), with this discharge. One that
// ends where another starts goes on in it.
void add_river(Scene& scene, double discharge_m3_s, int i, int j, int di, int dj, int cells) {
    for (int k = 0; k < cells; ++k, i += di, j += dj) {
        scene.area_m2(i, j) = discharge_m3_s / scene_discharge_per_m2;
        scene.receiver(i, j) = static_cast<std::uint32_t>(scene.z.index(i + di, j + dj));
    }
    scene.rivers = true;
}

// Puts a world under the scene's ground and sediment. The ground becomes the world's own sum of
// its bedrock and sediment, which rounding can make differ.
void put_world(Scene& scene, lm::World world) {
    world.sediment = scene.sediment;
    world.bedrock = scene.z;
    for (std::size_t k = 0; k < scene.z.size(); ++k) {
        world.bedrock.values()[k] -= world.sediment.values()[k];
    }
    scene.z = world.elevation();
    scene.world = std::move(world);
}

// A view of the point above cell (i, j) at height_m (true metres).
SceneView view_of(const Scene& scene, double i, double j, double height_m, double azimuth_deg,
                  double elevation_deg, double distance_m, double exaggeration = 1.0) {
    SceneView view;
    view.camera.target = {(i + 0.5) * scene.z.dx(), (j + 0.5) * scene.z.dx(),
                          height_m * exaggeration};
    view.camera.azimuth_deg = azimuth_deg;
    view.camera.elevation_deg = elevation_deg;
    view.camera.distance_m = distance_m;
    view.exaggeration = exaggeration;
    return view;
}

// The same of the finest ground of a scene with a world, and the eye clear of it, as in the app.
SceneView seated_view(const Scene& scene, double i, double j, double azimuth_deg,
                      double elevation_deg, double distance_m, double exaggeration = 1.0) {
    const lm::DetailSource source = detail_of(scene);
    const int finest = lm::detail_finest_level(scene.z.dx());
    SceneView view =
        view_of(scene, i, j, 0.0, azimuth_deg, elevation_deg, distance_m, exaggeration);
    lm::vec3& target = view.camera.target;
    target.z = exaggeration * lm::drawn_level_at(source, finest, {target.x, target.y});
    view.camera = lm::lifted(view.camera, source, finest, exaggeration);
    return view;
}

// A view of the free camera, as in flight, from this drawn height over the finest ground at (i, j)
// of a scene with a world.
SceneView flying_view(const Scene& scene, double i, double j, double over_ground_m,
                      double heading_deg, double pitch_deg, double exaggeration) {
    const lm::WorldPoint place{(i + 0.5) * scene.z.dx(), (j + 0.5) * scene.z.dx()};
    const double ground_m = lm::drawn_level_at(
        detail_of(scene), lm::detail_finest_level(scene.z.dx()), place);
    SceneView view;
    view.free = {.eye = {place.x, place.y, exaggeration * ground_m + over_ground_m},
                 .heading_deg = heading_deg,
                 .pitch_deg = pitch_deg};
    view.exaggeration = exaggeration;
    return view;
}

// The lighting normal, the colour ramp, the bare rock and the sun: a round hill
// with slopes from 0 to 56 degrees on every side, with ripples so that
// neighbouring normals differ.
Scene slopes_scene() {
    Scene scene = dry_scene("normal, ramp, sun", side, side, 10.0, [](int i, int j) {
        const double r = std::hypot(i - 23.5, j - 23.5) / 18.0;
        const double hill = r < 1.0 ? 135.0 * (1.0 - r) * (1.0 - r) : 0.0;
        return 5.0 + hill + 2.0 * std::sin(0.9 * i) * std::cos(0.7 * j);
    });
    scene.views = {view_of(scene, 23.5, 23.5, 30.0, 0.0, 60.0, 650.0),
                   view_of(scene, 23.5, 23.5, 30.0, 315.0, 45.0, 700.0, 3.0)};
    scene.needs = {Branch::land, Branch::rock, Branch::unlit};
    return scene;
}

// The drawn level and the shoreline: a sea along a wavy coast, a lake in a bowl
// whose rim is partly lower than its water, and a second lake at another level.
Scene water_scene() {
    const auto bowl = [](int i, int j) { return std::hypot(i - 31.0, j - 24.0); };
    Scene scene = dry_scene("drawn level, shoreline", side, side, 10.0, [&](int i, int j) {
        const double coast = 1.3 * (i - 12.0) + 3.0 * std::sin(0.45 * j);
        return std::min(coast, 14.0 + 2.2 * bowl(i, j));
    });
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            if (i < 20 && scene.z(i, j) < scene.fill.sea_level_m) {
                make_sea(scene, i, j);
            } else if (bowl(i, j) < 8.0 && scene.z(i, j) <= 26.0) {
                make_lake(scene, i, j, 27.0);
            }
        }
    }
    for (int j = 36; j < 42; ++j) {
        for (int i = 30; i < 40; ++i) {
            make_lake(scene, i, j, scene.z(i, j) + 4.0);
        }
    }
    // Shallower than lm::min_drawn_depth_m: drawn as dry, by the shader's texture and the CPU alike.
    for (int j = 14; j < 18; ++j) {
        for (int i = 21; i < 24; ++i) {
            make_lake(scene, i, j, scene.z(i, j) + 0.3);
        }
    }
    scene.views = {view_of(scene, 23.5, 23.5, 10.0, 20.0, 55.0, 650.0),
                   view_of(scene, 31.0, 24.0, 25.0, 250.0, 30.0, 250.0, 3.0)};
    scene.needs = {Branch::land, Branch::water};
    return scene;
}

// The river paint, on flat ground: a river that another joins and makes wider, one that
// the scenic look draws at the width cap, one leaving a lake and under the last, and one
// below the scale of sizes. Seen in both looks from near, where they are the same, from
// where a pixel is some metres and the scenic factor between 1 and 10, and from beyond
// the cap on cells per pixel. The joining river turns by 45 degrees where it joins, and
// the one below the scale turns by 90 and by 135. None is so large that the accurate look has
// to search as far as the scenic one.
Scene river_scene() {
    Scene scene = dry_scene("river paint", side, side, 30.0, [](int, int) { return 20.0; });
    for (int j = 22; j < 27; ++j) {
        for (int i = 8; i < 14; ++i) {
            make_lake(scene, i, j, 21.0);
        }
    }
    add_river(scene, 0.8, 42, 12, -1, 0, 18);
    add_river(scene, 0.25, 36, 24, -1, -1, 12);
    add_river(scene, 1.05, 24, 12, -1, 0, 18);  // where they have joined
    add_river(scene, 20.0, 42, 42, -1, -1, 22);
    add_river(scene, 0.1, 13, 24, 1, 0, 20);  // out of the lake
    add_river(scene, 0.1, 9, 24, 1, 0, 4);    // inside it: no pieces
    add_river(scene, 0.01, 10, 5, 1, 0, 20);
    add_river(scene, 0.01, 30, 5, 0, -1, 3);
    add_river(scene, 0.01, 30, 2, 1, 1, 4);
    SceneView steep = view_of(scene, 23.5, 23.5, 20.0, 0.0, 75.0, 1900.0);
    steep.viewport = {200, 150};
    SceneView far = view_of(scene, 23.5, 23.5, 20.0, 0.0, 75.0, 3600.0);
    far.viewport = {100, 75};
    for (SceneView view : {view_of(scene, 24.0, 13.0, 20.0, 30.0, 50.0, 200.0),
                           view_of(scene, 23.5, 23.5, 20.0, 0.0, 40.0, 1450.0), steep, far}) {
        for (const lm::Look look : {lm::Look::accurate, lm::Look::scenic}) {
            view.look = look;
            scene.views.push_back(view);
        }
    }
    scene.needs = {Branch::river,         Branch::river_capped,    Branch::river_line,
                   Branch::river_law,     Branch::river_widened,   Branch::river_width_cap,
                   Branch::water};
    return scene;
}

// The river paint over a coloured ground: the uplift and the sediment rise and fall along the
// rivers and across them, the uplift from sinking to rising and the sediment through the cut
// of the rivers' colour, and the hard rock lies in blocks that they cross.
Scene coloured_river_scene(const char* name, lm::GroundColour ground, std::vector<Branch> needs) {
    Scene scene = river_scene();
    scene.name = name;
    scene.ground = ground;
    scene.uplift_factor = lm::Field2D<double>(side, side, scene.z.dx());
    scene.k_factor = lm::Field2D<double>(side, side, scene.z.dx());
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            const double swing = std::sin(0.31 * i) * std::cos(0.23 * j);
            const double wave = 0.5 + 0.45 * swing;
            scene.uplift_factor(i, j) = 0.95 * swing;
            // From 2 mm, below the scale, to 500 m, above it.
            scene.sediment(i, j) = 0.002 * std::pow(250000.0, 1.0 - wave);
            scene.k_factor(i, j) = (i / 5 + j / 4) % 2 == 0 ? 0.3 : 1.0;
        }
    }
    scene.needs = std::move(needs);
    return scene;
}

// Rivers the scenic look widens by its whole factor, from 120 m a pixel, wider than their
// line and narrower than the cap. One turns by 90 degrees twice, the other is joined by
// one that turns by 45 to do so.
Scene scenic_far_scene() {
    Scene scene = dry_scene("scenic from afar", side, side, 100.0, [](int, int) { return 20.0; });
    add_river(scene, 24.0, 42, 14, -1, 0, 18);
    add_river(scene, 24.0, 24, 14, 0, -1, 6);
    add_river(scene, 24.0, 24, 8, -1, 0, 18);
    add_river(scene, 12.0, 42, 34, -1, 0, 12);
    add_river(scene, 8.0, 42, 22, -1, 1, 12);
    add_river(scene, 20.0, 30, 34, -1, 0, 24);
    SceneView view = view_of(scene, 23.5, 23.5, 20.0, 0.0, 85.0, 10900.0);
    view.viewport = {100, 75};
    view.look = lm::Look::scenic;
    scene.views = {view};
    scene.needs = {Branch::river, Branch::river_widened};
    return scene;
}

// Only small rivers, from as far: the scenic look draws them as lines, which then decide
// how far a pixel searches.
Scene scenic_lines_scene() {
    Scene scene = scenic_far_scene();
    scene.name = "scenic lines from afar";
    scene.area_m2.fill(0.0);
    add_river(scene, 1.0, 42, 14, -1, 0, 36);
    add_river(scene, 0.1, 42, 34, -1, 0, 36);
    scene.needs = {Branch::river, Branch::river_line};
    return scene;
}

// A river beyond the scale of sizes, and at the width cap by the law alone.
Scene large_river_scene() {
    Scene scene = dry_scene("largest river", side, side, 30.0, [](int, int) { return 20.0; });
    add_river(scene, 3000.0, 40, 30, -1, 0, 34);
    scene.views = {view_of(scene, 23.5, 23.5, 20.0, 0.0, 40.0, 1450.0)};
    scene.needs = {Branch::river, Branch::river_width_cap};
    return scene;
}

// The haze: broad hills of a map 48 km across, from high up and from low down.
Scene haze_scene() {
    Scene scene = dry_scene("haze", side, side, 1000.0, [](int i, int j) {
        const double s = std::sin(0.2 * i) * std::sin(0.17 * j);
        return 100.0 + 2500.0 * s * s;
    });
    scene.views = {view_of(scene, 23.5, 23.5, 500.0, 30.0, 45.0, 80000.0),
                   view_of(scene, 23.5, 4.0, 2000.0, 0.0, 8.0, 9000.0)};
    scene.needs = {Branch::land};
    return scene;
}

// The patches and their slide: a strip long enough for five levels, whose last index
// is odd at levels 0 and 1, with sea on the last columns' southern part. The sea
// starts at cell (1020, 8): two cells from the dry vertices of level 1 beside it, so
// that taking neighbouring cells for neighbouring mesh vertices shows. Seen at its
// eastern end from near by, at level 0, and from further west, at level 1 sliding
// to level 2: with these pictures level 1 ends at 512 cells from the eye and slides
// between 358 and 486.
Scene mesh_scene() {
    constexpr int nx = 1030;
    constexpr int ny = 24;
    Scene scene = dry_scene("patches and sliding", nx, ny, 1.0, [](int i, int j) {
        // Different on odd cells, which a coarser level skips but its normals must
        // not read either.
        return 4.0 + 2.5 * std::sin(0.55 * i) * std::cos(0.45 * j) + (i % 2 + j % 2) * 0.8 -
               (i >= 1020 && j <= 8 ? 8.0 : 0.0);
    });
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (scene.z(i, j) < scene.fill.sea_level_m) {
                make_sea(scene, i, j);
            }
        }
    }
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            scene.sediment(i, j) = (i + 2 * j) % 5 * 0.3 * lm::sand_full_m;
            scene.gravel(i, j) = (i + 3 * j) % 7 / 6.0;
        }
    }
    const auto from_afar = [&](double azimuth_deg, double elevation_deg, double distance_m) {
        SceneView view = view_of(scene, 1014.0, 11.0, 4.0, azimuth_deg, elevation_deg,
                                 distance_m, 2.0);
        view.viewport = {400, 400};
        return view;
    };
    scene.views = {view_of(scene, 1014.0, 11.0, 4.0, 40.0, 50.0, 55.0, 2.0),
                   from_afar(90.0, 20.0, 400.0), from_afar(75.0, 50.0, 440.0)};
    scene.needs = {Branch::land,      Branch::water,  Branch::last_band,
                   Branch::part_sand, Branch::gravel, Branch::coarse,
                   Branch::sliding};
    return scene;
}

// The sediment tint: the hill of the first scene under sediment that goes from
// none in the west to more than the full tint in the east, patchy, so that it
// meets bare rock, the ramp and cells of other thickness. Over it gravel, from none in the
// south to all in the north.
Scene sediment_scene() {
    Scene scene = slopes_scene();
    scene.name = "sediment tint";
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            const double east = (i - 8.0) / 24.0 * lm::sand_full_m;
            scene.sediment(i, j) = std::max(0.0, east) * (j % 5 == 0 ? 0.4 : 1.0);
            scene.gravel(i, j) = j / (side - 1.0);
        }
    }
    scene.needs = {Branch::land, Branch::rock, Branch::sand, Branch::part_sand, Branch::gravel};
    return scene;
}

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

// The depth buffer: ground a few hundred metres and 170 to 400 km from the eye in
// one picture, at the closest distance of 100 m cells (2 cells, so near is 0.2 m).
// A strip 410 km long has a high plateau at each end and ridges across it, 25.6 km
// apart (256 cells, so that a coarser mesh still has them). The eye stands on a
// plateau, whose edge hides the nearer ridges, and looks down along the strip. A
// line of sight through one ridge meets the next, and every other ridge has the
// full sediment tint, so a pixel where the depth cannot tell the two apart is far
// off. The mesh is drawn from west to east and a tie keeps what was drawn first:
// that is right looking east and wrong looking west, hence a view from each end.
// The ground is high up, where there is little haze.
Scene depth_scene() {
    constexpr int nx = 4096;
    constexpr int ny = 256;
    constexpr int ridge_cells = 256;
    constexpr int plateau_cells = 8;
    constexpr double plateau_m = 32000.0;
    Scene scene = dry_scene("depth, near and far", nx, ny, 100.0, [](int i, int) {
        if (i <= plateau_cells || i >= nx - 1 - plateau_cells) {
            return plateau_m;
        }
        return 10000.0 + 2000.0 * std::cos(2.0 * std::numbers::pi * i / ridge_cells);
    });
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const int ridge = (i + ridge_cells / 2) / ridge_cells;
            scene.sediment(i, j) = ridge % 2 == 1 ? 2.0 * lm::sand_full_m : 0.0;
        }
    }
    scene.views = {view_of(scene, 4.0, 127.5, plateau_m, 90.0, 20.0, 200.0),
                   view_of(scene, nx - 5.0, 127.5, plateau_m, 270.0, 20.0, 200.0)};
    scene.needs = {Branch::land, Branch::sand};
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

// The sea 60 m down, on its way to -120 m, where the colours start.
Scene low_water_scene() {
    Scene scene = moved_by(water_scene(), -60.0);
    scene.name = "shoreline, low sea";
    scene.colours_from_m = -120.0;
    return scene;
}

// The sea at its lowest, seen from orbits and in flight.
Scene low_fine_scene() {
    Scene scene = moved_by(flown_over_scene(), -60.0);
    scene.name = "finer ground, low sea";
    return scene;
}

}  // namespace

lm::DetailSource detail_of(const Scene& scene) {
    return scene.water ? lm::detail_source(*scene.world, scene.z, *scene.water)
                       : lm::detail_source(*scene.world, scene.z, scene.fill);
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

std::vector<Scene> shading_scenes() {
    return {slopes_scene(),   water_scene(),  river_scene(), scenic_far_scene(), scenic_lines_scene(),
            large_river_scene(),
            haze_scene(),     mesh_scene(),   sediment_scene(), flown_over_scene(),
            missing_scene(),  filled_scene(), floor_scene(), depth_scene(),
            coloured_river_scene("river paint, hardness", lm::GroundColour::hardness,
                                 {Branch::on_hardness, Branch::hard_edge, Branch::river_on_rock,
                                  Branch::water}),
            coloured_fine_scene("finer ground, hardness", lm::GroundColour::hardness,
                                {Branch::on_hardness, Branch::hard_edge, Branch::fine,
                                 Branch::from_cells, Branch::unlit}),
            coloured_fine_scene("finer ground, area", lm::GroundColour::area,
                                {Branch::on_area, Branch::sea_cell_land}),
            coloured_floor_scene(),
            coloured_river_scene("river paint, sediment", lm::GroundColour::sediment,
                                 {Branch::on_sediment, Branch::river_on_dark,
                                  Branch::river_on_light, Branch::water}),
            coloured_river_scene("river paint, uplift", lm::GroundColour::uplift,
                                 {Branch::on_uplift, Branch::river_on_light, Branch::water}),
            coloured_fine_scene("finer ground, sediment", lm::GroundColour::sediment,
                                {Branch::on_sediment, Branch::fine, Branch::from_cells,
                                 Branch::sand}),
            low_water_scene(), low_fine_scene()};
}

Scene layers_scene() {
    constexpr int n = 64;
    constexpr int sea_ends = 14;
    // A cell is 100 m^2, and rivers start at 1000 (scene_river_threshold_m2).
    Scene scene = dry_scene("layers", n, n, 10.0, [](int i, int j) {
        return 1.5 * (i - sea_ends) + 6.0 * std::sin(0.4 * i) * std::cos(0.35 * j) - 7.0;
    });
    scene.uplift_factor = lm::Field2D<double>(n, n, 10.0);
    scene.k_factor = lm::Field2D<double>(n, n, 10.0);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            // Every fourth row a river, that runs on under the lake and into the sea. Its first
            // cell has just the threshold's area.
            const bool river = j % 4 == 1;
            scene.area_m2(i, j) = (river ? 2000.0 : 110.0) * std::pow(1.15, n - i);
            if (!river) {
                scene.area_m2(i, j) = std::min(scene.area_m2(i, j), 900.0);
            } else if (i == n - 1) {
                scene.area_m2(i, j) = scene_river_threshold_m2;
            }
            scene.uplift_factor(i, j) = std::sin(0.21 * i + 0.17 * j);
            // From none to 200 m, beyond both ends of the scale.
            scene.sediment(i, j) =
                (i + j) % 9 == 0 ? 0.0 : 200.0 * std::pow(0.5 + 0.5 * std::cos(0.15 * j), 5.0);
            scene.k_factor(i, j) = (i / 6 + j / 7) % 2 == 0 ? 0.3 : 1.0;
            if (i < sea_ends && scene.z(i, j) < scene.fill.sea_level_m) {
                make_sea(scene, i, j);
            } else if (i >= 30 && i < 42 && j >= 24 && j < 38) {
                make_lake(scene, i, j, scene.z(i, j) + 1.0 + 3.0 * (i - 30));
            }
        }
    }
    return scene;
}
