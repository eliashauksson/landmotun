#pragma once

// Maps that the tests of lm_detail share.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/rng.hpp"
#include "core/units.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "io/config.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"

struct DetailMap {
    lm::World world;
    lm::Field2D<double> ground;
    lm::DepressionFill fill;
    std::optional<lm::GroundWater> rivers = {};  // with the fill above, where it has any

    lm::DetailSource source() const {
        return rivers ? lm::detail_source(world, ground, *rivers)
                      : lm::detail_source(world, ground, fill);
    }
    lm::MapExtent extent() const { return lm::map_extent(ground); }
    // The drawn water value of a cell, and of every cell.
    double water_at(int i, int j) const {
        return lm::drawn_water(fill.lake_depth(i, j), fill.sea(i, j) != 0);
    }
    lm::Field2D<double> water() const {
        lm::Field2D<double> values = ground;
        for (int j = 0; j < ground.ny(); ++j) {
            for (int i = 0; i < ground.nx(); ++i) {
                values(i, j) = water_at(i, j);
            }
        }
        return values;
    }
    // Whether a cell of the (2 r + 1)^2 around (i, j) is drawn as water, or as dry.
    bool wet_within(int i, int j, int r) const { return any_within(i, j, r, true); }
    bool dry_within(int i, int j, int r) const { return any_within(i, j, r, false); }
    bool any_within(int i, int j, int r, bool wet) const {
        for (int nj = j - r; nj <= j + r; ++nj) {
            for (int ni = i - r; ni <= i + r; ++ni) {
                if (ground.in_bounds(ni, nj) && (water_at(ni, nj) != 0.0) == wet) {
                    return true;
                }
            }
        }
        return false;
    }
};

inline bool same_values(const lm::TileValues& a, const lm::TileValues& b) {
    return a.ground_m == b.ground_m && a.level_m == b.level_m &&
           a.water_depth_m == b.water_depth_m && a.sand == b.sand && a.gravel == b.gravel &&
           a.slope_x == b.slope_x && a.slope_y == b.slope_y;
}

inline bool same_tile(const lm::Tile& a, const lm::Tile& b) {
    return a.patch == b.patch && a.levels.min_m == b.levels.min_m &&
           a.levels.max_m == b.levels.max_m &&
           std::equal(a.vertices.begin(), a.vertices.end(), b.vertices.begin(), b.vertices.end(),
                      [](const lm::TileVertex& x, const lm::TileVertex& y) {
                          return same_values(x.own, y.own) && same_values(x.next, y.next);
                      });
}

// A dry map of this ground, all bedrock.
inline DetailMap dry_map(lm::Field2D<double> ground, std::uint64_t seed = 5) {
    DetailMap map;
    map.world.bedrock = ground;
    map.world.sediment = lm::Field2D<double>(ground.nx(), ground.ny(), ground.dx());
    map.world.seed = seed;
    map.fill.lake_depth = map.world.sediment;
    map.fill.sea = lm::Field2D<std::uint8_t>(ground.nx(), ground.ny(), ground.dx());
    map.ground = std::move(ground);
    return map;
}

// Dry heights within 50 m of 0, different in every cell, with sediment on some cells
// and layers of hard and soft rock.
inline DetailMap rough_map(int nx, int ny, double dx) {
    lm::Xoshiro256ss rng(static_cast<std::uint64_t>(nx) * 1000u + static_cast<std::uint64_t>(ny));
    lm::Field2D<double> ground(nx, ny, dx);
    for (double& z : ground.values()) {
        z = -50.0 + 100.0 * rng.uniform01();
    }
    DetailMap map = dry_map(std::move(ground));
    for (std::size_t k = 0; k < map.ground.size(); ++k) {
        const double loose = rng.uniform01() < 0.4 ? 1.5 * rng.uniform01() : 0.0;
        map.world.sediment.values()[k] = loose;
        map.world.bedrock.values()[k] -= loose;
    }
    map.ground = map.world.elevation();
    map.world.geology = lm::make_geology(map.ground, 3,
                                         {.layer_thickness_m = 10.0,
                                          .hard_fraction = 0.5,
                                          .hard_k_factor = 0.5,
                                          .dip_deg = 2.0,
                                          .dip_direction_deg = 45.0,
                                          .fold_amplitude_m = 0.0,
                                          .fold_wavelength_m = 1000.0});
    return map;
}

// Moves the ground of a cell to z under its sediment.
inline void set_ground(DetailMap& map, int i, int j, double z) {
    map.world.bedrock(i, j) = z - map.world.sediment(i, j);
    map.ground(i, j) = map.world.bedrock(i, j) + map.world.sediment(i, j);
}

// Puts a cell under a lake.
inline void put_lake(DetailMap& map, int i, int j, double level_m, double depth_m) {
    set_ground(map, i, j, level_m - depth_m);
    map.fill.lake_depth(i, j) = depth_m;
}

// Makes the first columns sea. Their ground must be below it.
inline void put_sea(DetailMap& map, int columns) {
    for (int j = 0; j < map.ground.ny(); ++j) {
        for (int i = 0; i < columns; ++i) {
            map.fill.sea(i, j) = 1;
        }
    }
}

// rough_map with sea along the west edge, below a steep coast, and lakes: one of 3 x 3
// cells, one in the corner, and one too shallow to be drawn.
inline DetailMap wet_map(int nx, int ny, double dx) {
    DetailMap map = rough_map(nx, ny, dx);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            set_ground(map, i, j, i < 2 ? -20.0 - i : map.ground(i, j) + 60.0);
        }
    }
    put_sea(map, 2);
    const auto lake = [&](int i, int j, double depth) {
        if (map.ground.in_bounds(i, j)) {
            put_lake(map, i, j, 30.0, depth);
        }
    };
    for (int j = 10; j < 13; ++j) {
        for (int i = 11; i < 14; ++i) {
            lake(i, j, 2.0 + i - 11);
        }
    }
    lake(nx - 1, ny - 1, 5.0);
    lake(18, 5, 0.5 * lm::min_drawn_depth_m);
    return map;
}

// The map this many metres higher: the ground, the rock with its layers, and the sea.
inline DetailMap moved(DetailMap map, double metres) {
    for (double& z : map.ground.values()) {
        z += metres;
    }
    for (double& z : map.world.bedrock.values()) {
        z += metres;
    }
    for (double& offset : map.world.geology.offset_m.values()) {
        offset -= metres;
    }
    map.fill.sea_level_m += metres;
    if (map.rivers) {
        map.rivers->fill.sea_level_m += metres;
    }
    return map;
}

// Two lakes, at 30 and 40 m, and the sea, with one dry cell between each two of them:
// column 3 between the sea and both lakes, and row 9 between the lakes. Those cells are
// lower than the upper lake, which no real fill leaves, so that the ground must be held.
inline DetailMap two_levels_map() {
    lm::Xoshiro256ss rng(21);
    lm::Field2D<double> ground(24, 24, 100.0);
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 24; ++i) {
            const bool between = i <= 7 && j >= 4 && j <= 14;
            ground(i, j) = i < 3     ? -6.0 - i
                           : between ? 31.0 + 4.0 * rng.uniform01()
                                     : 41.0 + 40.0 * rng.uniform01();
        }
    }
    DetailMap map = dry_map(std::move(ground));
    put_sea(map, 3);
    for (int i = 4; i < 8; ++i) {
        for (int j = 4; j < 9; ++j) {
            put_lake(map, i, j, 30.0, 1.0 + i % 3);
            put_lake(map, i, j + 6, 40.0, 1.0 + j % 3);
        }
    }
    return map;
}

// A lake at 50 m in a steep bank, two dry cells up from a sea coast, on cells of 12.5 m:
// from the west the sea, a shore cell at 1 m, one at 5 m beside neither water, a shore
// cell at 51 m and the lake.
inline DetailMap steep_bank_map() {
    lm::Xoshiro256ss rng(23);
    lm::Field2D<double> ground(16, 16, 12.5);
    for (int j = 0; j < 16; ++j) {
        for (int i = 0; i < 16; ++i) {
            const double base = i < 5 ? -5.0 : i == 5 ? 1.0 : i == 6 ? 5.0 : 51.0;
            ground(i, j) = base + 0.5 * rng.uniform01();
        }
    }
    DetailMap map = dry_map(std::move(ground));
    put_sea(map, 5);
    for (int j = 0; j < 16; ++j) {
        for (int i = 8; i < 13; ++i) {
            put_lake(map, i, j, 50.0, 2.0);
        }
    }
    return map;
}

// A lake at 30 m, 2 m deep, with a ring two cells wide around it that is 0.2 m deep and so
// drawn as dry, in ground a few metres higher.
inline DetailMap shallow_margin_map() {
    lm::Xoshiro256ss rng(22);
    lm::Field2D<double> ground(16, 16, 100.0);
    for (double& z : ground.values()) {
        z = 30.5 + 8.0 * rng.uniform01();
    }
    DetailMap map = dry_map(std::move(ground));
    for (int j = 3; j < 12; ++j) {
        for (int i = 3; i < 12; ++i) {
            const bool ring = i <= 4 || i >= 10 || j <= 4 || j >= 10;
            put_lake(map, i, j, 30.0, ring ? 0.2 : 2.0);
        }
    }
    return map;
}

// A lake of 8 x 6 cells at 30 m, 2 m deep, in a ring of dry cells, two wide, 1 to 5 cm above
// it, with ground 6 to 9 m higher behind. The base dips below the lake along the ring, so its
// shores are held: straight for 6 and 8 cells, with four right-angled corners.
inline DetailMap low_bench_map() {
    lm::Xoshiro256ss rng(24);
    lm::Field2D<double> ground(18, 16, 100.0);
    for (int j = 0; j < 16; ++j) {
        for (int i = 0; i < 18; ++i) {
            const bool ring = i >= 3 && i < 15 && j >= 3 && j < 13;
            ground(i, j) = ring ? 30.01 + 0.04 * rng.uniform01() : 36.0 + 3.0 * rng.uniform01();
        }
    }
    DetailMap map = dry_map(std::move(ground));
    for (int j = 5; j < 11; ++j) {
        for (int i = 5; i < 13; ++i) {
            put_lake(map, i, j, 30.0, 2.0);
        }
    }
    return map;
}

// Sandy delta land, 1.4 to 1.9 m high, beside sea that is depth_m deep: from south to north a
// straight front, a cape, a bay and the front again. In the north-east a lake at 40 m, its bed
// depth_m below that, in flat land 0.4 to 0.9 m above it. That land is so wide, and the lake so
// high, that no base beside the one water reads the land or the level of the other.
inline DetailMap delta_front_map(double dx, double depth_m) {
    constexpr double lake_level_m = 40.0;
    DetailMap map = dry_map(lm::Field2D<double>(24, 24, dx));
    map.world.sediment.fill(2.0);
    for (int j = 0; j < 24; ++j) {
        const int coast = j >= 3 && j < 6 ? 5 : j >= 10 && j < 13 ? 11 : 8;
        for (int i = 0; i < 24; ++i) {
            const double above_m = 0.4 + 0.1 * ((3 * i + 5 * j) % 6);
            const bool by_lake = i >= 15 && j >= 15;
            if (i < coast) {
                set_ground(map, i, j, -depth_m);
                map.fill.sea(i, j) = 1;
            } else if (i >= 19 && i < 22 && j >= 19 && j < 22) {
                put_lake(map, i, j, lake_level_m, depth_m);
            } else {
                set_ground(map, i, j, above_m + (by_lake ? lake_level_m : 1.0));
            }
        }
    }
    return map;
}

// configs/check-64.toml with rock layers, stepped `years` on: sea, lakes, and sediment
// in both once it has run.
inline DetailMap check_map(double years) {
    lm::Config config =
        lm::load_config(std::filesystem::path(LM_SOURCE_DIR) / "configs" / "check-64.toml");
    config.geology.hard_fraction = 0.4;
    DetailMap map;
    map.world = lm::generate_world(config);
    if (years > 0.0) {
        lm::CommandQueue commands;
        lm::run(map.world, commands, config.boundary, config.processes(),
                config.time.dt_yr * lm::seconds_per_year,
                lm::whole_steps(years, config.time.dt_yr));
    }
    map.ground = map.world.elevation();
    map.fill = lm::fill_depressions(map.ground, config.boundary);
    return map;
}
