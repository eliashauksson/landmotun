#include "shading_scenes.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "scene_parts.hpp"

namespace {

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

// The sea 60 m down, on its way to -120 m, where the colours start.
Scene low_water_scene() {
    Scene scene = moved_by(water_scene(), -60.0);
    scene.name = "shoreline, low sea";
    scene.colours_from_m = -120.0;
    return scene;
}

}  // namespace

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
