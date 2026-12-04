#include "sim/evolution.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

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

StepReport advance(World& world, const BoundaryConfig& boundary, const ErosionConfig& erosion,
                   const HillslopeConfig& hillslope, double dt_s, std::vector<Timing>& timings) {
    if (!(std::isfinite(dt_s) && dt_s > 0.0)) {
        throw std::invalid_argument("advance: the step length must be finite and positive");
    }
    check_forcing(world.forcing);
    const double rise = world.forcing.uplift_m_per_yr * (dt_s / seconds_per_year);
    if (!std::isfinite(rise)) {
        throw std::invalid_argument("advance: the uplift in one step is not finite");
    }
    Field2D<double>& bedrock = world.bedrock;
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
    const double k_dt = erosion.k * (dt_s / seconds_per_year);
    if (!std::isfinite(k_dt)) {
        throw std::invalid_argument("advance: erosion in one step is not finite");
    }
    const bool erodes = k_dt != 0.0;
    const double diffusivity = hillslope.diffusivity_m2_per_yr;
    if (!(std::isfinite(diffusivity) && diffusivity >= 0.0)) {
        throw std::invalid_argument(
            "advance: the hillslope diffusivity must be finite and at least 0");
    }
    const double d_dt_m2 = diffusivity * (dt_s / seconds_per_year);
    const bool diffuses = d_dt_m2 != 0.0;
    if (diffuses) {
        diffusion_substeps(d_dt_m2, bedrock.dx());  // refuses too many, or a D * dt not finite
    }
    double largest_height_m = 0.0;  // after uplift
    if (erodes || diffuses) {
        for (const double thickness : world.sediment.values()) {
            if (thickness != 0.0) {
                throw std::invalid_argument(
                    "advance: erosion and diffusion need a world without sediment, until M4 "
                    "handles it");
            }
        }
        for (const double z : bedrock.values()) {
            largest_height_m = std::max(largest_height_m, std::abs(z));
        }
        largest_height_m += rise;
    }
    // A flux is a difference of two heights, and a cell adds up four of them.
    if (diffuses && !std::isfinite(4.0 * largest_height_m)) {
        throw std::invalid_argument("advance: diffusion would overflow at these heights");
    }

    const Field2D<double> ground = world.elevation();
    DepressionFill fill;
    {
        const ScopedTimer timer("fill", timings);
        fill = fill_depressions(ground, boundary);
    }
    FlowRouting routing;
    Drainage drainage;
    if (erodes) {
        {
            const ScopedTimer timer("routing", timings);
            routing = route_flow(ground, fill);
        }
        {
            const ScopedTimer timer("drainage", timings);
            drainage = accumulate_drainage(routing, fill, world.forcing.rain_m_per_yr);
        }
        // F grows with the area and with 1 / d, and the heights stay within the
        // largest one, so if the biggest F is safe, so is every cell.
        double largest_area_m2 = 0.0;
        for (const double area : drainage.area_m2.values()) {
            largest_area_m2 = std::max(largest_area_m2, area);
        }
        const double largest_f = erosion.n == 1.0
                                     ? (k_dt * std::pow(largest_area_m2, erosion.m)) / bedrock.dx()
                                     : (k_dt * std::pow(largest_area_m2, erosion.m)) /
                                           std::pow(bedrock.dx(), erosion.n);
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

    // Allocated here, so that running out of memory cannot stop a step half done.
    std::vector<double> diffusion_space(diffuses ? bedrock.size() : 0);

    // From here on nothing throws, so the world is changed whole or not at all.
    StepReport report;
    {
        const ScopedTimer timer("uplift", timings);
        if (rise != 0.0) {
            const auto base = fill.base_level.values();
            const auto heights = bedrock.values();
            // The intended input, counted apart from the loop that raises the
            // cells.
            std::size_t cells = heights.size();
            for (const auto is_base : base) {
                cells -= is_base != 0 ? 1 : 0;
            }
            CompensatedSum rounding_m;
            for (std::size_t k = 0; k < heights.size(); ++k) {
                if (base[k] == 0) {
                    heights[k] += rise;
                    rounding_m.add(half_spacing(heights[k]));
                }
            }
            const double dx2 = bedrock.dx() * bedrock.dx();
            report.uplift_m3 = (static_cast<double>(cells) * rise) * dx2;
            report.rounding_m3 = rounding_m.value() * dx2;
        }
    }
    if (erodes) {
        const ScopedTimer timer("erosion", timings);
        const ErosionReport eroded =
            erode_stream_power(bedrock, fill, routing, drainage.area_m2, k_dt, erosion.m, erosion.n);
        report.erosion_m3 = eroded.volume_m3;
        report.rounding_m3 += eroded.rounding_m3;
        report.eroded_cells = eroded.eroded_cells;
        report.clamped_cells = eroded.clamped_cells;
        report.bisected_cells = eroded.bisected_cells;
        report.unconverged_cells = eroded.unconverged_cells;
        report.iterations = eroded.iterations;
    }
    if (diffuses) {
        const ScopedTimer timer("diffusion", timings);
        const DiffusionReport diffused = diffuse_hillslope(bedrock, fill, d_dt_m2, diffusion_space);
        report.diffusion_in_m3 = diffused.in_m3;
        report.diffusion_out_m3 = diffused.out_m3;
        report.rounding_m3 += diffused.rounding_m3;
        report.substeps = diffused.substeps;
    }
    world.time_s += dt_s;
    return report;
}

bool RunResult::rock_balances() const { return std::abs(rock.residual()) <= rock_limit_m3; }

RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary,
              const ErosionConfig& erosion, const HillslopeConfig& hillslope, double dt_s,
              std::int64_t steps) {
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
        const StepReport step =
            advance(world, boundary, erosion, hillslope, dt_s, step_timings);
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
