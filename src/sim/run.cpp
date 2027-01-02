#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/kept_blocks.hpp"
#include "sim/cell_loops.hpp"
#include "sim/evolution.hpp"

namespace lm {

namespace {

// dx2 times the compensated sum of both layers, m^3.
double rock_storage_m3(const World& world) {
    const auto bedrock = world.bedrock.values();
    const auto sediment = world.sediment.values();
    if (bedrock.size() != sediment.size()) {
        throw std::invalid_argument("run: bedrock and sediment are on different grids");
    }
    // One sum: rounded each on its own, two that nearly cancel would be off by more than
    // ITS LIMIT (sim/evolution.hpp) allows.
    const auto [heights_m] =
        detail::sum_cells<1>(bedrock.size(), [&](std::size_t k, auto& sum) {
            sum[0].add(bedrock[k]);
            sum[0].add(sediment[k]);
        });
    const double dx = world.bedrock.dx();
    return heights_m * (dx * dx);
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

// Adds one step's report to the totals and counts the step. The timings, the
// ledger's storage and its limit are run's.
void add_step(RunResult& result, const StepReport& step) {
    result.rock.inputs.add(step.uplift_m3);
    result.rock.inputs.add(step.diffusion_in_m3);
    result.rock.outputs.add(step.sinking_m3);
    result.rock.outputs.add(step.delivered_m3);
    result.rock.outputs.add(step.diffusion_out_m3);
    result.rock.outputs.add(step.slide_out_m3);
    result.rock.outputs.add(step.handed_out_m3);
    result.slide_cut_m3.add(step.slide_cut_m3);
    result.slide_deposited_m3.add(step.slide_deposited_m3);
    result.slide_lake_m3.add(step.slide_lake_m3);
    result.slide_out_m3.add(step.slide_out_m3);
    result.handed_creep_m3.add(step.handed_creep_m3);
    result.handed_debris_m3.add(step.handed_debris_m3);
    result.handed_lake_m3.add(step.handed_lake_m3);
    result.handed_out_m3.add(step.handed_out_m3);
    result.river_cells += step.river_cells;
    result.hillside_cells += step.hillside_cells;
    result.floor_cells += step.floor_cells;
    result.slide_sweeps += step.slide_sweeps;
    result.most_slide_sweeps = std::max(result.most_slide_sweeps, step.slide_sweeps);
    result.slid_cells += step.slid_cells;
    result.slide_left_over_m = std::max(result.slide_left_over_m, step.slide_left_over_m);
    result.rock.outputs.add(-step.delta_m3);  // what the sea kept did not leave
    result.rock.outputs.add(-step.marsh_m3);  // nor what marshes kept
    result.delta_m3.add(step.delta_m3);
    result.delta_export_m3.add(step.delta_export_m3);
    result.delta_bypass_m3.add(step.delta_bypass_m3);
    result.marsh_m3.add(step.marsh_m3);
    result.shut_in_fans += step.shut_in_fans;
    result.uplift_m3.add(step.uplift_m3);
    result.sinking_m3.add(step.sinking_m3);
    result.delivered_m3.add(step.delivered_m3);
    result.eroded_m3.add(step.eroded_m3);
    result.deposited_m3.add(step.deposited_m3);
    result.lake_river_m3.add(step.lake_river_m3);
    result.lake_creep_m3.add(step.lake_creep_m3);
    result.full_lakes += step.full_lakes;
    result.diffusion_in_m3.add(step.diffusion_in_m3);
    result.diffusion_out_m3.add(step.diffusion_out_m3);
    result.substeps = step.substeps;
    result.passes += step.passes;
    result.most_passes = std::max(result.most_passes, step.passes);
    result.lowest_flux_m = std::min(result.lowest_flux_m, step.lowest_flux_m);
    result.eroded_cells += step.eroded_cells;
    result.deposited_cells += step.deposited_cells;
    result.clamped_cells += step.clamped_cells;
    result.bisected_cells += step.bisected_cells;
    result.unconverged_cells += step.unconverged_cells;
    result.iterations += step.iterations;
    ++result.steps;
}

}  // namespace

bool RunResult::rock_balances() const { return std::abs(rock.residual()) <= rock_limit_m3; }

RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary,
              const Processes& processes, double dt_s, std::int64_t steps,
              const GroundWater* water) {
    if (steps < 0) {
        throw std::invalid_argument("run: the number of steps must not be negative");
    }
    RunResult result;
    result.timings = {{"setup", 0.0},    {"fill", 0.0},       {"routing", 0.0},
                      {"order", 0.0},    {"drainage", 0.0},   {"uplift", 0.0},
                      {"erosion", 0.0},  {"layers", 0.0},     {"diffusion", 0.0},
                      {"landslides", 0.0}, {"handover", 0.0}, {"floors", 0.0}, {"lakes", 0.0},
                      {"deltas", 0.0}};
    const double storage_start = rock_storage_m3(world);
    result.rock.storage_start.add(storage_start);

    CompensatedSum rounding_m3;
    std::vector<Timing> step_timings;
    // From step to step.
    const KeepBlocks keep(kept_bytes_per_cell * world.bedrock.size());
    for (std::int64_t n = 0; n < steps; ++n) {
        KeepBlocks::next_step();
        commands.apply_due(world.forcing, world.time_s, dt_s);
        step_timings.clear();
        // The water handed in is of the first step's ground only.
        const StepReport step = advance(world, boundary, processes, dt_s, step_timings,
                                        std::exchange(water, nullptr));
        add_step(result, step);
        rounding_m3.add(step.rounding_m3);
        for (const Timing& timing : step_timings) {
            const auto total = std::ranges::find(result.timings, timing.name, &Timing::name);
            if (total == result.timings.end()) {
                throw std::logic_error("run: the stage " + timing.name + " is not in its list");
            }
            total->seconds += timing.seconds;
        }
    }

    const double storage_end = rock_storage_m3(world);
    result.rock.storage_end.add(storage_end);
    result.rock_limit_m3 =
        rounding_m3.value() + 4.0 * unit_roundoff *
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
