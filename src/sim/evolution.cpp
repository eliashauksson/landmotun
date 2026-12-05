#include "sim/evolution.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

#include "core/units.hpp"
#include "sim/depressions.hpp"
#include "sim/diffusion.hpp"
#include "sim/drainage.hpp"
#include "sim/flow.hpp"

namespace lm {

namespace {

// dx2 times the compensated sum of the bedrock heights, m^3.
double rock_storage_m3(const World& world) {
    CompensatedSum heights;
    for (const double z : world.bedrock.values()) {
        heights.add(z);
    }
    const double dx = world.bedrock.dx();
    return heights.value() * (dx * dx);
}

// 1000 as "1000", 0.1 as "0.1".
std::string number(double value) {
    std::ostringstream out;
    out << std::setprecision(15) << value;
    return out.str();
}

std::string steps_text(double steps) {
    return number(steps) + (steps == 1.0 ? " step" : " steps");
}

// The root of x + g * x^n = x_up in (0, x_up], by SLOPE EXPONENT of evolution.hpp.
struct Root {
    double x = 0.0;
    int iterations = 0;
    bool bisected = false;
    bool converged = false;
};

Root solve_slope_exponent(double g, double n, double x_up) {
    Root root;
    double lo = 0.0;
    double hi = x_up;
    double x = x_up;
    for (int iteration = 1; iteration <= newton_max_iterations; ++iteration) {
        root.iterations = iteration;
        const double f = (x + g * std::pow(x, n)) - x_up;
        if (f == 0.0) {
            root.converged = true;
            break;
        }
        if (f > 0.0) {
            hi = x;
        } else {
            lo = x;
        }
        const double slope = 1.0 + (g * n) * std::pow(x, n - 1.0);
        double next = x - f / slope;
        const bool done = std::isfinite(slope) && std::abs(next - x) <= newton_tolerance * next;
        if (!done && (!std::isfinite(slope) || !(next > lo && next < hi))) {
            next = 0.5 * (lo + hi);
            root.bisected = true;
        }
        x = next;
        if (done) {
            root.converged = true;
            break;
        }
    }
    root.x = x;
    return root;
}

}  // namespace

ErosionReport erode_stream_power(Field2D<double>& bedrock, const DepressionFill& fill,
                                 const FlowRouting& routing, const Field2D<double>& area_m2,
                                 double k_dt, double m, double n) {
    const auto same_grid = [&bedrock](const auto& field) {
        return field.nx() == bedrock.nx() && field.ny() == bedrock.ny();
    };
    if (!(same_grid(fill.filled) && same_grid(fill.lake_depth) && same_grid(fill.base_level) &&
          same_grid(routing.receiver) && same_grid(area_m2) &&
          routing.stack.size() == bedrock.size())) {
        throw std::invalid_argument("erode_stream_power: the layers are on different grids");
    }
    if (!(std::isfinite(k_dt) && k_dt >= 0.0)) {
        throw std::invalid_argument("erode_stream_power: k_dt must be finite and at least 0");
    }
    if (!(m >= 0.0 && m <= 2.0)) {
        throw std::invalid_argument("erode_stream_power: m must be between 0 and 2");
    }
    if (!(n >= 0.5 && n <= 4.0)) {
        throw std::invalid_argument("erode_stream_power: n must be between 0.5 and 4");
    }
    const bool direct = n == 1.0;

    const auto width = static_cast<std::uint32_t>(bedrock.nx());
    const double dx = bedrock.dx();
    const double diagonal_m = std::sqrt(2.0) * dx;
    const auto heights = bedrock.values();
    const auto filled = fill.filled.values();
    const auto receiver = routing.receiver.values();
    const auto area = area_m2.values();

    ErosionReport report;
    CompensatedSum eroded_m;
    CompensatedSum rounding_m;
    for (const std::uint32_t c : routing.stack) {
        if (fill.holds_level(c)) {
            continue;
        }
        const std::uint32_t r = receiver[c];
        const double b = fill.holds_level(r) ? filled[r] : heights[r];
        const double z_up = heights[c];
        if (!(z_up > b)) {
            continue;
        }
        const bool diagonal = c % width != r % width && c / width != r / width;
        const double d = diagonal ? diagonal_m : dx;
        double z;
        if (direct) {
            const double f = (k_dt * std::pow(area[c], m)) / d;
            z = (z_up + f * b) / (1.0 + f);
        } else {
            const double g = (k_dt * std::pow(area[c], m)) / std::pow(d, n);
            const Root root = solve_slope_exponent(g, n, z_up - b);
            z = b + root.x;
            report.iterations += static_cast<std::size_t>(root.iterations);
            report.bisected_cells += root.bisected ? 1 : 0;
            report.unconverged_cells += root.converged ? 0 : 1;
        }
        bool clamped = false;
        if (z < b) {
            z = b;
            clamped = true;
        }
        if (z > z_up) {
            z = z_up;
            clamped = true;
        }
        heights[c] = z;
        const double erosion_m = z_up - z;
        if (erosion_m > 0.0) {
            eroded_m.add(erosion_m);
            rounding_m.add(half_spacing(erosion_m));
            ++report.eroded_cells;
        }
        report.clamped_cells += clamped ? 1 : 0;
    }
    const double dx2 = dx * dx;
    report.volume_m3 = eroded_m.value() * dx2;
    report.rounding_m3 = rounding_m.value() * dx2;
    return report;
}

namespace {

// What a step does, from its length and the configs.
struct StepAmounts {
    double rise_m = 0.0;   // uplift
    double k_dt = 0.0;     // k * (dt in years); 0: no erosion
    double d_dt_m2 = 0.0;  // diffusivity * (dt in years), m^2; 0: no diffusion
    bool erodes() const { return k_dt != 0.0; }
    bool diffuses() const { return d_dt_m2 != 0.0; }
};

// The checks of step 0 on the step, the forcing, the grids and the configs.
StepAmounts check_step_amounts(const World& world, const ErosionConfig& erosion,
                               const HillslopeConfig& hillslope, double dt_s) {
    if (!(std::isfinite(dt_s) && dt_s > 0.0)) {
        throw std::invalid_argument("advance: the step length must be finite and positive");
    }
    check_forcing(world.forcing);
    StepAmounts amounts;
    amounts.rise_m = world.forcing.uplift_m_per_yr * (dt_s / seconds_per_year);
    if (!std::isfinite(amounts.rise_m)) {
        throw std::invalid_argument("advance: the uplift in one step is not finite");
    }
    const Field2D<double>& bedrock = world.bedrock;
    if (world.sediment.nx() != bedrock.nx() || world.sediment.ny() != bedrock.ny()) {
        throw std::invalid_argument("advance: bedrock and sediment are on different grids");
    }
    if (!(std::isfinite(erosion.k) && erosion.k >= 0.0)) {
        throw std::invalid_argument("advance: erosion k must be finite and at least 0");
    }
    if (!(erosion.m >= 0.0 && erosion.m <= 2.0)) {
        throw std::invalid_argument("advance: erosion m must be between 0 and 2");
    }
    if (!(erosion.n >= 0.5 && erosion.n <= 4.0)) {
        throw std::invalid_argument("advance: erosion n must be between 0.5 and 4");
    }
    amounts.k_dt = erosion.k * (dt_s / seconds_per_year);
    if (!std::isfinite(amounts.k_dt)) {
        throw std::invalid_argument("advance: erosion in one step is not finite");
    }
    const double diffusivity = hillslope.diffusivity_m2_per_yr;
    if (!(std::isfinite(diffusivity) && diffusivity >= 0.0)) {
        throw std::invalid_argument(
            "advance: the hillslope diffusivity must be finite and at least 0");
    }
    amounts.d_dt_m2 = diffusivity * (dt_s / seconds_per_year);
    if (amounts.diffuses()) {
        // Refuses too many substeps, or a D * dt not finite.
        diffusion_substeps(amounts.d_dt_m2, bedrock.dx());
    }
    return amounts;
}

// Erosion and diffusion cannot handle sediment yet.
void refuse_sediment(const Field2D<double>& sediment) {
    for (const double thickness : sediment.values()) {
        if (thickness != 0.0) {
            throw std::invalid_argument(
                "advance: erosion and diffusion need a world without sediment, until M4 "
                "handles it");
        }
    }
}

// The largest height in size after uplift, m, for the overflow checks.
double largest_height_after_uplift(const Field2D<double>& bedrock, double rise_m) {
    double largest_m = 0.0;
    for (const double z : bedrock.values()) {
        largest_m = std::max(largest_m, std::abs(z));
    }
    return largest_m + rise_m;
}

// F grows with the area and with 1 / d, and the heights stay within the largest
// one, so if the biggest F is safe, so is every cell.
void check_erosion_overflow(const Field2D<double>& area_m2, const ErosionConfig& erosion,
                            double k_dt, double largest_height_m) {
    double largest_area_m2 = 0.0;
    for (const double area : area_m2.values()) {
        largest_area_m2 = std::max(largest_area_m2, area);
    }
    const double largest_f =
        erosion.n == 1.0
            ? (k_dt * std::pow(largest_area_m2, erosion.m)) / area_m2.dx()
            : (k_dt * std::pow(largest_area_m2, erosion.m)) / std::pow(area_m2.dx(), erosion.n);
    const bool safe =
        erosion.n == 1.0
            ? std::isfinite(largest_f) && std::isfinite((1.0 + largest_f) * largest_height_m)
            : std::isfinite(largest_f) &&
                  std::isfinite(largest_f * std::pow(2.0 * largest_height_m, erosion.n));
    if (!safe) {
        throw std::invalid_argument(
            "advance: erosion in one step would overflow (k, the step and the drainage area "
            "are too large)");
    }
}

// Whether water handed to a step can be its water: the same edges and the
// ground's grid. That it is of this ground is the caller's promise.
bool water_fits(const GroundWater& water, const Field2D<double>& ground,
                const BoundaryConfig& boundary) {
    return water.boundary == boundary && same_grid(water.fill.filled, ground);
}

// A step that can no longer fail: its amounts, the water of its start and the
// working space.
struct PreparedStep {
    StepAmounts amounts;
    const GroundWater* handed = nullptr;  // the caller's water, if it fits
    // What the step computed itself, in place of or without the handed water.
    std::optional<DepressionFill> own_fill;
    FlowRouting own_routing;
    std::optional<Drainage> own_drainage;
    std::vector<double> diffusion_space;  // empty unless diffusion runs

    const DepressionFill& fill() const { return own_fill ? *own_fill : handed->fill; }
    // These two only if erosion runs.
    const FlowRouting& routing() const { return handed ? handed->routing : own_routing; }
    const Drainage& drainage() const { return own_drainage ? *own_drainage : handed->drainage; }
};

// Step 0, with every refusal. Changes nothing in the world.
PreparedStep prepare_step(const World& world, const BoundaryConfig& boundary,
                          const ErosionConfig& erosion, const HillslopeConfig& hillslope,
                          double dt_s, const GroundWater* water,
                          std::vector<Timing>& timings) {
    PreparedStep step;
    step.amounts = check_step_amounts(world, erosion, hillslope, dt_s);
    const bool erodes = step.amounts.erodes();
    const bool diffuses = step.amounts.diffuses();
    double largest_height_m = 0.0;
    if (erodes || diffuses) {
        refuse_sediment(world.sediment);
        largest_height_m = largest_height_after_uplift(world.bedrock, step.amounts.rise_m);
    }
    // A flux is a difference of two heights, and a cell adds up four of them.
    if (diffuses && !std::isfinite(4.0 * largest_height_m)) {
        throw std::invalid_argument("advance: diffusion would overflow at these heights");
    }

    if (water && water_fits(*water, world.bedrock, boundary)) {
        step.handed = water;
    }
    const double rain = world.forcing.rain_m_per_yr;
    if (erodes) {
        if (!step.handed) {
            GroundWater own = ground_water(world.elevation(), boundary, rain, timings);
            step.own_fill = std::move(own.fill);
            step.own_routing = std::move(own.routing);
            step.own_drainage = std::move(own.drainage);
        } else if (step.handed->rain_m_per_yr != rain) {
            const ScopedTimer timer("drainage", timings);
            step.own_drainage = accumulate_drainage(step.handed->routing, step.handed->fill, rain);
        }
    } else if (!step.handed) {
        const Field2D<double> ground = world.elevation();
        const ScopedTimer timer("fill", timings);
        step.own_fill = fill_depressions(ground, boundary);
    }
    if (erodes) {
        check_erosion_overflow(step.drainage().area_m2, erosion, step.amounts.k_dt,
                               largest_height_m);
    }
    // Allocated here, so that running out of memory cannot stop a step half done.
    step.diffusion_space.resize(diffuses ? world.bedrock.size() : 0);
    return step;
}

// Raises every cell that is not base level, and enters the uplift in report.
void apply_uplift(Field2D<double>& bedrock, const DepressionFill& fill, double rise_m,
                  StepReport& report) {
    if (rise_m == 0.0) {
        return;
    }
    const auto base = fill.base_level.values();
    const auto heights = bedrock.values();
    // The intended input, counted apart from the loop that raises the cells.
    std::size_t cells = heights.size();
    for (const auto is_base : base) {
        cells -= is_base != 0 ? 1 : 0;
    }
    CompensatedSum rounding_m;
    for (std::size_t k = 0; k < heights.size(); ++k) {
        if (base[k] == 0) {
            heights[k] += rise_m;
            rounding_m.add(half_spacing(heights[k]));
        }
    }
    const double dx2 = bedrock.dx() * bedrock.dx();
    report.uplift_m3 = (static_cast<double>(cells) * rise_m) * dx2;
    report.rounding_m3 = rounding_m.value() * dx2;
}

void apply_erosion(Field2D<double>& bedrock, const PreparedStep& step,
                   const ErosionConfig& erosion, StepReport& report) {
    const ErosionReport eroded =
        erode_stream_power(bedrock, step.fill(), step.routing(), step.drainage().area_m2,
                           step.amounts.k_dt, erosion.m, erosion.n);
    report.erosion_m3 = eroded.volume_m3;
    report.rounding_m3 += eroded.rounding_m3;
    report.eroded_cells = eroded.eroded_cells;
    report.clamped_cells = eroded.clamped_cells;
    report.bisected_cells = eroded.bisected_cells;
    report.unconverged_cells = eroded.unconverged_cells;
    report.iterations = eroded.iterations;
}

void apply_diffusion(Field2D<double>& bedrock, PreparedStep& step, StepReport& report) {
    const DiffusionReport diffused =
        diffuse_hillslope(bedrock, step.fill(), step.amounts.d_dt_m2, step.diffusion_space);
    report.diffusion_in_m3 = diffused.in_m3;
    report.diffusion_out_m3 = diffused.out_m3;
    report.rounding_m3 += diffused.rounding_m3;
    report.substeps = diffused.substeps;
}

// Uplift, erosion and diffusion, one after another.
StepReport apply_step(Field2D<double>& bedrock, PreparedStep& step, const ErosionConfig& erosion,
                      std::vector<Timing>& timings) {
    StepReport report;
    {
        const ScopedTimer timer("uplift", timings);
        apply_uplift(bedrock, step.fill(), step.amounts.rise_m, report);
    }
    if (step.amounts.erodes()) {
        const ScopedTimer timer("erosion", timings);
        apply_erosion(bedrock, step, erosion, report);
    }
    if (step.amounts.diffuses()) {
        const ScopedTimer timer("diffusion", timings);
        apply_diffusion(bedrock, step, report);
    }
    return report;
}

}  // namespace

StepReport advance(World& world, const BoundaryConfig& boundary, const ErosionConfig& erosion,
                   const HillslopeConfig& hillslope, double dt_s, std::vector<Timing>& timings,
                   const GroundWater* water) {
    PreparedStep step = prepare_step(world, boundary, erosion, hillslope, dt_s, water, timings);
    // From here on nothing throws, so the world is changed whole or not at all.
    const StepReport report = apply_step(world.bedrock, step, erosion, timings);
    world.time_s += dt_s;
    return report;
}

bool RunResult::rock_balances() const { return std::abs(rock.residual()) <= rock_limit_m3; }

RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary,
              const ErosionConfig& erosion, const HillslopeConfig& hillslope, double dt_s,
              std::int64_t steps, const GroundWater* water) {
    if (steps < 0) {
        throw std::invalid_argument("run: the number of steps must not be negative");
    }
    RunResult result;
    result.timings = {{"fill", 0.0},   {"routing", 0.0}, {"drainage", 0.0},
                      {"uplift", 0.0}, {"erosion", 0.0}, {"diffusion", 0.0}};
    const double storage_start = rock_storage_m3(world);
    result.rock.storage_start.add(storage_start);

    CompensatedSum rounding_m3;
    std::vector<Timing> step_timings;
    for (std::int64_t n = 0; n < steps; ++n) {
        commands.apply_due(world.forcing, world.time_s, dt_s);
        step_timings.clear();
        // The water handed in is of the first step's ground only.
        const StepReport step = advance(world, boundary, erosion, hillslope, dt_s,
                                        step_timings, std::exchange(water, nullptr));
        result.rock.inputs.add(step.uplift_m3);
        result.rock.inputs.add(step.diffusion_in_m3);
        result.rock.outputs.add(step.erosion_m3);
        result.rock.outputs.add(step.diffusion_out_m3);
        result.uplift_m3.add(step.uplift_m3);
        result.erosion_m3.add(step.erosion_m3);
        result.diffusion_in_m3.add(step.diffusion_in_m3);
        result.diffusion_out_m3.add(step.diffusion_out_m3);
        result.substeps = step.substeps;
        result.eroded_cells += step.eroded_cells;
        result.clamped_cells += step.clamped_cells;
        result.bisected_cells += step.bisected_cells;
        result.unconverged_cells += step.unconverged_cells;
        result.iterations += step.iterations;
        rounding_m3.add(step.rounding_m3);
        for (const Timing& timing : step_timings) {
            for (Timing& total : result.timings) {
                if (total.name == timing.name) {
                    total.seconds += timing.seconds;
                }
            }
        }
        ++result.steps;
    }

    const double storage_end = rock_storage_m3(world);
    result.rock.storage_end.add(storage_end);
    constexpr double u = std::numeric_limits<double>::epsilon() / 2.0;  // 2^-53
    result.rock_limit_m3 =
        rounding_m3.value() + 4.0 * u *
                                  (std::abs(storage_start) + std::abs(result.rock.inputs.value()) +
                                   std::abs(result.rock.outputs.value()) +
                                   std::abs(storage_end));
    return result;
}

std::int64_t whole_steps(double years, double dt_yr) {
    if (!(std::isfinite(dt_yr) && dt_yr > 0.0)) {
        throw std::invalid_argument("the time step must be finite and positive");
    }
    if (!(std::isfinite(years) && years >= 0.0)) {
        throw std::invalid_argument("the number of years must be finite and at least 0");
    }
    const double ratio = years / dt_yr;
    if (!(ratio <= 9007199254740992.0)) {  // 2^53
        throw std::invalid_argument("too many time steps");
    }
    const double steps = std::round(ratio);
    if (std::abs(ratio - steps) > std::min(1e-9 * ratio, 1e-3)) {
        const double below = std::floor(ratio);
        throw std::invalid_argument(
            number(years) + " years is not a whole number of steps of dt_yr = " + number(dt_yr) +
            ": the nearest are " + number(below * dt_yr) + " years (" + steps_text(below) +
            ") and " + number((below + 1.0) * dt_yr) + " years (" + steps_text(below + 1.0) +
            ")");
    }
    return static_cast<std::int64_t>(steps);
}

}  // namespace lm
