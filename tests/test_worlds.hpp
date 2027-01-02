#pragma once

// Small worlds and settings that the stepping tests share.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include "core/config.hpp"
#include "core/units.hpp"
#include "sim/erosion.hpp"
#include "sim/evolution.hpp"
#include "sim/flow.hpp"
#include "sim/world.hpp"

inline constexpr double year = lm::seconds_per_year;

inline double total(std::span<const double> values) {
    double sum = 0.0;
    for (const double v : values) {
        sum += v;
    }
    return sum;
}
inline double total(const lm::Field2D<double>& z) { return total(z.values()); }

// The cell that (i, j) of nx x ny cells goes to under one of the 8 symmetries of a grid.
inline std::size_t turned(int i, int j, int nx, int ny, int symmetry) {
    if ((symmetry & 1) != 0) {
        i = nx - 1 - i;
    }
    if ((symmetry & 2) != 0) {
        j = ny - 1 - j;
    }
    if ((symmetry & 4) != 0) {
        std::swap(i, j);
        nx = ny;
    }
    return static_cast<std::size_t>(j * nx + i);
}
// The same of a square grid.
inline std::size_t turned(int i, int j, int cells, int symmetry) {
    return turned(i, j, cells, cells, symmetry);
}

inline lm::Field2D<double> turned_field(const lm::Field2D<double>& field, int symmetry) {
    const int nx = field.nx();
    const int ny = field.ny();
    const bool swapped = (symmetry & 4) != 0;
    lm::Field2D<double> out(swapped ? ny : nx, swapped ? nx : ny, field.dx());
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            out.values()[turned(i, j, nx, ny, symmetry)] = field(i, j);
        }
    }
    return out;
}

// The world with its two layers and any valley floors turned so, on a square grid.
inline lm::World turned_world(const lm::World& world, int symmetry) {
    lm::World out = world;
    const int cells = world.bedrock.nx();
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            const std::size_t to = turned(i, j, cells, symmetry);
            out.bedrock.values()[to] = world.bedrock(i, j);
            out.sediment.values()[to] = world.sediment(i, j);
            if (!world.floor_width_m.empty()) {
                out.floor_width_m.values()[to] = world.floor_width_m(i, j);
                out.river_cut_m_per_yr.values()[to] = world.river_cut_m_per_yr(i, j);
            }
        }
    }
    return out;
}

// NaN if any difference is, which no comparison with a limit passes.
inline double largest_difference(const lm::Field2D<double>& a, const lm::Field2D<double>& b) {
    double largest = 0.0;
    for (std::size_t c = 0; c < a.size(); ++c) {
        const double difference = std::abs(a.values()[c] - b.values()[c]);
        if (std::isnan(difference)) {
            return difference;
        }
        largest = std::max(largest, difference);
    }
    return largest;
}

// Sediment eroded as bedrock is: one material. River and hillside cells alike.
inline lm::ErosionConfig one_material(double k, double m, double n, double g = 0.0) {
    return {k, m, n, g, k, g, 0.0, 0.0};
}

// `erosion` with river cells from this area up.
inline lm::ErosionConfig with_channels(lm::ErosionConfig erosion, double channel_area_m2) {
    erosion.channel_area_m2 = channel_area_m2;
    return erosion;
}

inline const lm::BoundaryConfig all_outlet{lm::EdgeKind::outlet, lm::EdgeKind::outlet,
                                           lm::EdgeKind::outlet, lm::EdgeKind::outlet};
// West edge an outlet, the rest closed.
inline const lm::BoundaryConfig west_outlet{lm::EdgeKind::outlet, lm::EdgeKind::closed,
                                            lm::EdgeKind::closed, lm::EdgeKind::closed};
// No erosion: k = 0 leaves a step as S22 made it.
inline const lm::ErosionConfig no_erosion = one_material(0.0, 0.5, 1.0);

// A flat world at a given height with nothing happening to it.
inline lm::World flat_world(int nx, int ny, double z, double dx = 100.0) {
    lm::World world;
    world.bedrock = lm::Field2D<double>(nx, ny, dx);
    world.bedrock.fill(z);
    world.sediment = lm::Field2D<double>(nx, ny, dx);
    world.rng = lm::make_world_rng(1);
    return world;
}

// Rough ground without a lake, partly under sediment, that rises inland from every edge
// by more than its noise.
inline lm::World island(int cells) {
    std::mt19937 random(5);  // the same numbers everywhere
    const auto unit = [&] { return static_cast<double>(random()) / 4294967296.0; };
    lm::World ground = flat_world(cells, cells, 0.0);
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            const int inland = std::min({i, j, cells - 1 - i, cells - 1 - j});
            ground.bedrock(i, j) = 100.0 + 30.0 * inland + 20.0 * unit();
            ground.sediment(i, j) = unit() < 0.3 ? 5.0 * unit() : 0.0;
        }
    }
    ground.forcing = {0.001, 1.0};
    return ground;
}

inline const lm::BoundaryConfig west_closed{lm::EdgeKind::closed, lm::EdgeKind::outlet,
                                            lm::EdgeKind::outlet, lm::EdgeKind::outlet};

// Random terrain with sea, lakes and closed ground.
inline lm::Config terrain_config() {
    lm::Config config;
    config.map = {.width_m = 12800.0, .nx = 64, .ny = 48};
    config.terrain = {.seed = 7,
                      .base_wavelength_m = 6400.0,
                      .relief_m = 800.0,
                      .octaves = 5,
                      .lacunarity = 2.0,
                      .gain = 0.5};
    config.boundary = west_closed;
    config.climate.rain_m_per_yr = 1.0;
    config.uplift.rate_m_per_yr = 0.001;
    return config;
}

// terrain_config with layers thin enough for a short run to cut through several.
inline lm::Config layered_config(double thickness_m, double hard_k_factor) {
    lm::Config config = terrain_config();
    config.geology = {.layer_thickness_m = thickness_m,
                      .hard_fraction = 0.5,
                      .hard_k_factor = hard_k_factor,
                      .dip_deg = 3.0,
                      .dip_direction_deg = 135.0,
                      .fold_amplitude_m = 50.0,
                      .fold_wavelength_m = 3000.0};
    return config;
}

// The same terrain on 300 x 217 cells: more than one of the PIECES OF THE STACK.
inline lm::Config large_terrain_config() {
    lm::Config config = terrain_config();
    config.map = {.width_m = 60000.0, .nx = 300, .ny = 217};
    return config;
}

// The routing with each river tree a piece of its own.
inline lm::FlowRouting cut_at_every_root(lm::FlowRouting routing) {
    routing.stack_cuts.clear();
    for (std::uint32_t at = 0; at < routing.stack.size(); ++at) {
        const std::uint32_t k = routing.stack[at];
        if (routing.receiver.values()[k] == k) {
            routing.stack_cuts.push_back(at);
        }
    }
    routing.stack_cuts.push_back(static_cast<std::uint32_t>(routing.stack.size()));
    return routing;
}

// Raises the ground so that its lowest cell is 1 m above sea level: no sea, so
// no deltas. The uplift map goes too, since it was made from the old coast.
inline void lift_above_sea(lm::World& world) {
    double lowest = world.bedrock.values()[0];
    for (const double z : world.bedrock.values()) {
        lowest = std::min(lowest, z);
    }
    for (double& z : world.bedrock.values()) {
        z += 1.0 - lowest;
    }
    world.uplift_factor = {};
}

// Every row is the same profile along i, so water runs west along each row.
// dx = 100 m, 3 rows.
inline lm::World profile_world(const std::vector<double>& profile) {
    lm::World world = flat_world(static_cast<int>(profile.size()), 3, 0.0);
    for (int j = 0; j < 3; ++j) {
        for (std::size_t i = 0; i < profile.size(); ++i) {
            world.bedrock(static_cast<int>(i), j) = profile[i];
        }
    }
    world.forcing = {0.0, 1.0};
    return world;
}

// The heights of the middle row.
inline std::vector<double> middle_row(const lm::World& world) {
    std::vector<double> row;
    for (int i = 0; i < world.bedrock.nx(); ++i) {
        row.push_back(world.bedrock(i, 1));
    }
    return row;
}

// One step of dt_s = 1 year (so dt_s / seconds_per_year is exactly 1). With
// m = 0 and k = dx, F = k * dt / dx = 1 in every cell, and a new height is the
// mean of the uplifted height and the base: exact for the dyadic heights used.
inline const lm::ErosionConfig mean_erosion = one_material(100.0, 0.0, 1.0);

// ONE EROSION without deposition (g = 0), in place on surface, which must
// already hold h_up, with an area that may be made up.
inline lm::ErosionReport erode_without_deposition(lm::Field2D<double>& surface,
                                            const lm::DepressionFill& fill,
                                            const lm::FlowRouting& routing,
                                            const lm::Field2D<double>& area_m2, double k_dt,
                                            double m, double n) {
    const lm::Field2D<double> after_uplift = surface;
    // With g = 0 the counts only divide 0.
    lm::Field2D<std::uint32_t> upstream_cells(surface.nx(), surface.ny(), surface.dx());
    upstream_cells.fill(1);
    lm::RawVector<double> q_in;
    lm::LakeGroups no_lakes;  // lake cells pass everything on
    const lm::Field2D<double> no_sediment(surface.nx(), surface.ny(), surface.dx());
    return lm::erode_and_deposit(surface, after_uplift, no_sediment, fill, routing, area_m2,
                                 upstream_cells,
                                 {.k_dt = k_dt, .m = m, .n = n, .k_dt_sediment = k_dt,
                                  .g_sediment = 0.0},
                                 q_in, no_lakes);
}

inline const lm::HillslopeConfig no_creep{0.0};
inline const lm::DeltaConfig test_delta{0.001, 0.05};
inline const lm::LandslideConfig no_slides{};

// The processes of a step with creep and slides, on slopes that fail often.
inline lm::Processes everything(const lm::ErosionConfig& erosion) {
    return {erosion, {0.5}, test_delta, {0.05, 0.1, 0.2}};
}

// The same, and fans in lakes of this topset slope.
inline lm::Processes with_lake_fans(lm::Processes processes, double slope = 0.001) {
    processes.delta.lake_topset_slope = slope;
    return processes;
}

// One call of advance, of dt_s = 1 year if not said.
inline lm::StepReport step_once(lm::World& world, const lm::BoundaryConfig& boundary,
                                const lm::ErosionConfig& erosion, double dt_s = year,
                                const lm::HillslopeConfig& creep = no_creep) {
    std::vector<lm::Timing> timings;
    return lm::advance(world, boundary, {erosion, creep, test_delta, no_slides}, dt_s, timings);
}

// The keys of THE BROAD PATTERN, with the fades at 0.
inline lm::UpliftConfig broad(double smoothing_m) {
    lm::UpliftConfig config;
    config.sinking_share = 0.5;
    config.smoothing_m = smoothing_m;
    config.full_rise_height_m = 100.0;
    config.full_sinking_depth_m = 200.0;
    return config;
}

// terrain_config with ground that sinks: 1110 of its 3072 cells (worked out in Python).
inline lm::Config sinking_config() {
    lm::Config config = terrain_config();
    const double rate = config.uplift.rate_m_per_yr;
    config.uplift = broad(1000.0);
    config.uplift.rate_m_per_yr = rate;
    return config;
}

// Every process of a step, valley floors too, for that world.
inline lm::Processes with_every_process(double g) {
    lm::Processes processes =
        with_lake_fans(everything(with_channels(one_material(1e-5, 0.5, 1.0, g), 2e5)));
    processes.floors = {1e-6, 3e-7, 2000.0};
    return processes;
}
