#pragma once

// Small worlds and settings that the stepping tests share.

#include "core/config.hpp"
#include "core/units.hpp"
#include "sim/world.hpp"

inline constexpr double year = lm::seconds_per_year;

inline const lm::BoundaryConfig all_outlet{lm::EdgeKind::outlet, lm::EdgeKind::outlet,
                                           lm::EdgeKind::outlet, lm::EdgeKind::outlet};
// West edge an outlet, the rest closed.
inline const lm::BoundaryConfig west_outlet{lm::EdgeKind::outlet, lm::EdgeKind::closed,
                                            lm::EdgeKind::closed, lm::EdgeKind::closed};
// No erosion: k = 0 leaves a step as S22 made it.
inline const lm::ErosionConfig no_erosion{0.0, 0.5, 1.0};

// A flat world at a given height with nothing happening to it.
inline lm::World flat_world(int nx, int ny, double z, double dx = 100.0) {
    lm::World world;
    world.bedrock = lm::Field2D<double>(nx, ny, dx);
    world.bedrock.fill(z);
    world.sediment = lm::Field2D<double>(nx, ny, dx);
    world.rng = lm::make_world_rng(1);
    return world;
}
