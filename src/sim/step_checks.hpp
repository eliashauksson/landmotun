#pragma once

// The checks of step 0 of ONE STEP (sim/evolution.hpp), for evolution.cpp alone. Each
// throws std::invalid_argument for what the step refuses, and changes nothing.

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/world.hpp"

namespace lm::detail {

// What a step does, from its length and the configs.
struct StepAmounts {
    double rise_m = 0.0;         // uplift, the most any cell moves
    double k_dt = 0.0;           // k * (dt in years), bedrock's
    double k_dt_sediment = 0.0;  // k_sediment * (dt in years); both 0: no erosion
    double d_dt_m2 = 0.0;        // diffusivity * (dt in years), m^2; 0: no diffusion
    bool slides = false;         // landslides, whatever dt is
    bool erodes() const { return k_dt != 0.0 || k_dt_sediment != 0.0; }
    bool diffuses() const { return d_dt_m2 != 0.0; }
    // Whether ground can move from one place to another.
    bool moves() const { return erodes() || diffuses() || slides; }
};

// The checks of step 0 on the step, the forcing, the grids and the configs.
StepAmounts check_step_amounts(const World& world, const Processes& processes, double dt_s);

void check_sediment(const Field2D<double>& sediment);

// A bound on the size of any ground height after uplift, m, for the overflow checks:
// rise_m is the most any cell moves, so it holds for ground that sinks too.
double largest_height_after_uplift(const World& world, double rise_m);

// Refuses an erosion that could overflow at the largest drainage area.
void check_erosion_overflow(const Field2D<double>& area_m2, const ErosionConfig& erosion,
                            double k_dt, double largest_height_m);

}  // namespace lm::detail
