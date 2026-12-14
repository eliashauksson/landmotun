#pragma once

// Maps that the tests of lm_detail share.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

#include "core/rng.hpp"
#include "core/units.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "io/config.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"

struct DetailMap {
    lm::World world;
    lm::Field2D<double> ground;
    lm::DepressionFill fill;

    lm::DetailSource source() const { return lm::detail_source(world, ground, fill); }
    lm::MapExtent extent() const {
        return {.nx = ground.nx(),
                .ny = ground.ny(),
                .dx = ground.dx(),
                .origin_x = ground.origin_x(),
                .origin_y = ground.origin_y()};
    }
    // The drawn water value of every cell.
    lm::Field2D<double> water() const {
        lm::Field2D<double> values = ground;
        for (std::size_t k = 0; k < values.size(); ++k) {
            values.values()[k] =
                lm::drawn_water(fill.lake_depth.values()[k], fill.sea.values()[k] != 0);
        }
        return values;
    }
    // Whether a cell of the (2 r + 1)^2 around (i, j) is drawn as water.
    bool wet_within(int i, int j, int r) const {
        for (int nj = j - r; nj <= j + r; ++nj) {
            for (int ni = i - r; ni <= i + r; ++ni) {
                if (ground.in_bounds(ni, nj) &&
                    lm::drawn_water(fill.lake_depth(ni, nj), fill.sea(ni, nj) != 0) != 0.0) {
                    return true;
                }
            }
        }
        return false;
    }
};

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

// rough_map with sea along the west edge, below a steep coast, and lakes: one of 3 x 3
// cells, one in the corner, and one too shallow to be drawn.
inline DetailMap wet_map(int nx, int ny, double dx) {
    DetailMap map = rough_map(nx, ny, dx);
    const auto set_ground = [&map](int i, int j, double z) {
        map.world.bedrock(i, j) = z - map.world.sediment(i, j);
        map.ground(i, j) = map.world.bedrock(i, j) + map.world.sediment(i, j);
    };
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (i < 2) {
                set_ground(i, j, -20.0 - i);
                map.fill.sea(i, j) = 1;
            } else {
                set_ground(i, j, map.ground(i, j) + 60.0);
            }
        }
    }
    const auto lake = [&](int i, int j, double depth) {
        if (map.ground.in_bounds(i, j)) {
            set_ground(i, j, 30.0 - depth);
            map.fill.lake_depth(i, j) = depth;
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

// Puts a cell of a dry_map under a lake.
inline void put_lake(DetailMap& map, int i, int j, double level_m, double depth_m) {
    map.ground(i, j) = level_m - depth_m;
    map.world.bedrock(i, j) = level_m - depth_m;
    map.fill.lake_depth(i, j) = depth_m;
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
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 3; ++i) {
            map.fill.sea(i, j) = 1;
        }
    }
    for (int i = 4; i < 8; ++i) {
        for (int j = 4; j < 9; ++j) {
            put_lake(map, i, j, 30.0, 1.0 + i % 3);
            put_lake(map, i, j + 6, 40.0, 1.0 + j % 3);
        }
    }
    return map;
}

// A lake at 30 m, 2 m deep, with a ring of cells around it that are 0.2 m deep and so
// drawn as dry, in ground a few metres higher.
inline DetailMap shallow_margin_map() {
    lm::Xoshiro256ss rng(22);
    lm::Field2D<double> ground(16, 16, 100.0);
    for (double& z : ground.values()) {
        z = 30.5 + 8.0 * rng.uniform01();
    }
    DetailMap map = dry_map(std::move(ground));
    for (int j = 4; j < 11; ++j) {
        for (int i = 4; i < 11; ++i) {
            const bool ring = i == 4 || i == 10 || j == 4 || j == 10;
            put_lake(map, i, j, 30.0, ring ? 0.2 : 2.0);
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
