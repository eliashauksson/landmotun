#include "sim/evolution.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

#include "core/units.hpp"
#include "sim/depressions.hpp"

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

// Half the spacing of doubles at |z|: the most that rounding to z can be off.
double half_spacing(double z) {
    const double magnitude = std::abs(z);
    return 0.5 * (std::nextafter(magnitude, std::numeric_limits<double>::infinity()) - magnitude);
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

}  // namespace

StepReport advance(World& world, const BoundaryConfig& boundary, double dt_s,
                   std::vector<Timing>& timings) {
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

    DepressionFill fill;
    {
        const ScopedTimer timer("fill", timings);
        fill = fill_depressions(world.elevation(), boundary);
    }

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
        world.time_s += dt_s;
    }
    return report;
}

bool RunResult::rock_balances() const { return std::abs(rock.residual()) <= rock_limit_m3; }

RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary, double dt_s,
              std::int64_t steps) {
    if (steps < 0) {
        throw std::invalid_argument("run: the number of steps must not be negative");
    }
    RunResult result;
    result.timings = {{"fill", 0.0}, {"uplift", 0.0}};
    const double storage_start = rock_storage_m3(world);
    result.rock.storage_start.add(storage_start);

    CompensatedSum rounding_m3;
    std::vector<Timing> step_timings;
    for (std::int64_t n = 0; n < steps; ++n) {
        commands.apply_due(world.forcing, world.time_s, dt_s);
        step_timings.clear();
        const StepReport step = advance(world, boundary, dt_s, step_timings);
        result.rock.inputs.add(step.uplift_m3);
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
