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
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/diffusion.hpp"
#include "sim/drainage.hpp"
#include "sim/flow.hpp"
#include "sim/geology.hpp"
#include "sim/lakes.hpp"
#include "sim/landslides.hpp"
#include "sim/layers.hpp"
#include "sim/uplift.hpp"

namespace lm {

namespace {

// dx2 times the compensated sum of both layers, m^3.
double rock_storage_m3(const World& world) {
    CompensatedSum heights;
    for (const double z : world.bedrock.values()) {
        heights.add(z);
    }
    for (const double thickness : world.sediment.values()) {
        heights.add(thickness);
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

// What a step does, from its length and the configs.
struct StepAmounts {
    double rise_m = 0.0;         // uplift
    double k_dt = 0.0;           // k * (dt in years), bedrock's
    double k_dt_sediment = 0.0;  // k_sediment * (dt in years); both 0: no erosion
    double d_dt_m2 = 0.0;        // diffusivity * (dt in years), m^2; 0: no diffusion
    bool slides = false;         // landslides, whatever dt is
    bool erodes() const { return k_dt != 0.0 || k_dt_sediment != 0.0; }
    bool diffuses() const { return d_dt_m2 != 0.0; }
    // Whether ground can move from one place to another.
    bool moves() const { return erodes() || diffuses() || slides; }
};

void check_landslides(const LandslideConfig& landslides) {
    for (const double slope : {landslides.sediment_slope, landslides.soft_rock_slope,
                               landslides.hard_rock_slope}) {
        if (!(slope >= 0.0 && slope <= max_landslide_slope)) {
            static_assert(max_landslide_slope == 100.0, "the message states it");
            throw std::invalid_argument("advance: the landslide slopes must be between 0 and 100");
        }
    }
}

// The checks of step 0 on the step, the forcing, the grids and the configs.
StepAmounts check_step_amounts(const World& world, const ErosionConfig& erosion,
                               const HillslopeConfig& hillslope, const DeltaConfig& delta,
                               double dt_s) {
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
    check_geology(world.geology, bedrock);
    for (const double k : {erosion.k, erosion.k_sediment}) {
        if (!(std::isfinite(k) && k >= 0.0)) {
            throw std::invalid_argument(
                "advance: erosion k and k_sediment must be finite and at least 0");
        }
    }
    if (!(erosion.m >= 0.0 && erosion.m <= 2.0)) {
        throw std::invalid_argument("advance: erosion m must be between 0 and 2");
    }
    if (!(erosion.n >= 0.5 && erosion.n <= 4.0)) {
        throw std::invalid_argument("advance: erosion n must be between 0.5 and 4");
    }
    for (const double g : {erosion.g, erosion.g_sediment}) {
        if (!(g >= 0.0 && g <= max_deposition_g)) {
            static_assert(max_deposition_g == 10.0, "the message states it");
            throw std::invalid_argument(
                "advance: erosion g and g_sediment must be between 0 and 10");
        }
    }
    amounts.k_dt = erosion.k * (dt_s / seconds_per_year);
    amounts.k_dt_sediment = erosion.k_sediment * (dt_s / seconds_per_year);
    if (!(std::isfinite(amounts.k_dt) && std::isfinite(amounts.k_dt_sediment))) {
        throw std::invalid_argument("advance: erosion in one step is not finite");
    }
    if (!(delta.topset_slope >= min_delta_slope && delta.topset_slope <= max_topset_slope &&
          delta.foreset_slope >= min_delta_slope && delta.foreset_slope <= max_foreset_slope)) {
        static_assert(min_delta_slope == 1e-6 && max_topset_slope == 1.0 &&
                          max_foreset_slope == 10.0,
                      "the message states them");
        throw std::invalid_argument(
            "advance: the delta slopes must be at least 1e-6, the topset at most 1 and the "
            "foreset at most 10");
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

void check_sediment(const Field2D<double>& sediment) {
    for (const double thickness : sediment.values()) {
        if (!(std::isfinite(thickness) && thickness >= 0.0)) {
            throw std::invalid_argument("advance: sediment must be finite and at least 0");
        }
    }
}

// The largest ground height in size after uplift, m, for the overflow checks.
double largest_height_after_uplift(const World& world, double rise_m) {
    const auto bedrock = world.bedrock.values();
    const auto sediment = world.sediment.values();
    double largest_m = 0.0;
    for (std::size_t k = 0; k < bedrock.size(); ++k) {
        largest_m = std::max(largest_m, std::abs(bedrock[k] + sediment[k]));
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

// A step that only its erosion's passes can still refuse: its amounts, the water
// of its start and the working space.
struct PreparedStep {
    StepAmounts amounts;
    const GroundWater* handed = nullptr;  // the caller's water, if it fits
    // What the step computed itself, in place of or without the handed water.
    std::optional<DepressionFill> own_fill;
    FlowRouting own_routing;
    std::optional<Drainage> own_drainage;
    // Working space, empty unless ground can move. surface is the
    // ground at the start of the step.
    Field2D<double> surface;
    Field2D<double> after_uplift;  // only if erosion runs
    Field2D<double> k_factor;      // only if landslides run on rock layers
    std::vector<double> space;     // the erosion's q_in, then the diffusion's
    LakeGroups lakes;              // empty unless ground can move, or no lake
    RiverMouths mouths;            // empty unless ground can move
    LandslideSpace slides;         // empty unless landslides run

    const DepressionFill& fill() const { return own_fill ? *own_fill : handed->fill; }
    // routing if ground can move, drainage only if erosion runs.
    const FlowRouting& routing() const { return handed ? handed->routing : own_routing; }
    const Drainage& drainage() const { return own_drainage ? *own_drainage : handed->drainage; }
};

// Fills in the water of step 1, taking the caller's where it fits. step.surface
// must hold the ground if the step moves any.
void find_water(PreparedStep& step, const World& world, const BoundaryConfig& boundary,
                const GroundWater* water, std::vector<Timing>& timings) {
    if (water && water_fits(*water, world.bedrock, boundary)) {
        step.handed = water;
    }
    const double rain = world.forcing.rain_m_per_yr;
    if (step.amounts.erodes()) {
        if (!step.handed) {
            GroundWater own = ground_water(step.surface, boundary, rain, timings);
            step.own_fill = std::move(own.fill);
            step.own_routing = std::move(own.routing);
            step.own_drainage = std::move(own.drainage);
        } else if (step.handed->rain_m_per_yr != rain) {
            const ScopedTimer timer("drainage", timings);
            step.own_drainage = accumulate_drainage(step.handed->routing, step.handed->fill, rain);
        }
    } else if (!step.handed) {
        if (step.amounts.moves()) {
            // The lakes need the routing to find where they spill.
            FilledAndRouted own = fill_and_route(step.surface, boundary, timings);
            step.own_fill = std::move(own.fill);
            step.own_routing = std::move(own.routing);
        } else {
            const Field2D<double> bare = world.elevation();
            const ScopedTimer timer("fill", timings);
            step.own_fill = fill_depressions(bare, boundary);
        }
    }
}

// Step 0, with every refusal but that of the passes. Changes nothing in the world.
PreparedStep prepare_step(const World& world, const BoundaryConfig& boundary,
                          const ErosionConfig& erosion, const HillslopeConfig& hillslope,
                          const DeltaConfig& delta, const LandslideConfig& landslides,
                          double dt_s, const GroundWater* water, std::vector<Timing>& timings) {
    PreparedStep step;
    step.amounts = check_step_amounts(world, erosion, hillslope, delta, dt_s);
    check_landslides(landslides);
    step.amounts.slides = landslides.on();
    const bool erodes = step.amounts.erodes();
    const bool diffuses = step.amounts.diffuses();
    const bool moves = step.amounts.moves();
    double largest_height_m = 0.0;
    if (moves) {
        check_sediment(world.sediment);
        largest_height_m = largest_height_after_uplift(world, step.amounts.rise_m);
    }
    // A flux is a difference of two heights, and a cell adds up four of them.
    if (diffuses && !std::isfinite(4.0 * largest_height_m)) {
        throw std::invalid_argument("advance: diffusion would overflow at these heights");
    }

    // The working space is allocated here, so that running out of memory cannot
    // stop a step half done. (What the erosion allocates itself, it does before
    // anything of the world changes; it runs first.)
    if (moves) {
        step.surface = world.elevation();
        step.space.resize(world.bedrock.size());
    }
    if (step.amounts.slides) {
        step.slides = LandslideSpace(world.bedrock.size());
    }
    find_water(step, world, boundary, water, timings);
    if (erodes) {
        // F grows with k, so the larger of the two materials' is enough. Rock
        // layers only lower bedrock's (a factor of at most 1). With deposition a
        // split's equivalent coefficient can be larger than this bound; if it
        // overflowed, the passes would refuse the height as not finite.
        check_erosion_overflow(step.drainage().area_m2, erosion,
                               std::max(step.amounts.k_dt, step.amounts.k_dt_sediment),
                               largest_height_m);
        step.after_uplift = step.surface;
    }
    if (step.amounts.slides) {
        step.k_factor = rock_k_factor(world.bedrock, world.geology);
    }
    // Refuses an uplift map on another grid, before anything is changed.
    const CellRise rise(step.amounts.rise_m, world.uplift_factor, step.fill());
    if (moves) {
        step.lakes = find_lake_groups(step.surface, step.fill(), step.routing(), rise);
        step.mouths = find_river_mouths(step.fill(), boundary);
    }
    return step;
}

// ONE EROSION on the working surface. The world is not touched; its layers are
// still those of the step's start.
void solve_erosion(PreparedStep& step, const World& world, const CellRise& rise,
                   const ErosionConfig& erosion, StepReport& report) {
    const double rise_m = step.amounts.rise_m;
    if (rise_m != 0.0) {
        const auto h_up = step.after_uplift.values();
        for (std::size_t k = 0; k < h_up.size(); ++k) {
            h_up[k] += rise(k);  // 0 on a cell that does not rise
        }
    }
    const ErosionReport eroded = erode_and_deposit(
        step.surface, step.after_uplift, world.sediment, step.fill(), step.routing(),
        step.drainage().area_m2, step.drainage().upstream_cells,
        {.k_dt = step.amounts.k_dt, .m = erosion.m, .n = erosion.n, .g = erosion.g,
         .rise_m = rise_m, .k_dt_sediment = step.amounts.k_dt_sediment,
         .g_sediment = erosion.g_sediment, .geology = &world.geology,
         .bedrock = world.bedrock.values()},
        step.space, step.lakes);
    // step.space holds the flux of the final heights, until diffusion reuses it.
    for (std::size_t i = 0; i < step.mouths.cells.size(); ++i) {
        step.mouths.volume_m[i] = step.space[step.mouths.cells[i]];
    }
    report.delivered_m3 = eroded.delivered_m3;
    report.eroded_m3 = eroded.eroded_m3;
    report.deposited_m3 = eroded.deposited_m3;
    report.rounding_m3 += eroded.rounding_m3;
    report.passes = eroded.passes;
    report.lowest_flux_m = eroded.lowest_flux_m;
    report.eroded_cells = eroded.eroded_cells;
    report.deposited_cells = eroded.deposited_cells;
    report.clamped_cells = eroded.clamped_cells;
    report.bisected_cells = eroded.bisected_cells;
    report.unconverged_cells = eroded.unconverged_cells;
    report.iterations = eroded.iterations;
}

// Raises every cell by its rise, lowering the offsets of any rock layers with it
// (UPLIFT, sim/geology.hpp), and enters the uplift in report.
void apply_uplift(Field2D<double>& bedrock, Geology& geology, const CellRise& rise,
                  StepReport& report) {
    if (rise.largest() == 0.0) {
        return;
    }
    const auto heights = bedrock.values();
    const auto offsets = geology.offset_m.values();  // empty on uniform rock
    // The intended input: the rises, summed apart from the heights they raise.
    CompensatedSum intended_m;
    CompensatedSum rounding_m;
    for (std::size_t k = 0; k < heights.size(); ++k) {
        const double r = rise(k);
        if (r != 0.0) {
            heights[k] += r;
            if (!offsets.empty()) {
                offsets[k] -= r;
            }
            intended_m.add(r);
            rounding_m.add(half_spacing(heights[k]));
        }
    }
    const double dx2 = bedrock.dx() * bedrock.dx();
    report.uplift_m3 = intended_m.value() * dx2;
    report.rounding_m3 += rounding_m.value() * dx2;
}

// The erosion's new heights into the layers, which uplift has already raised.
void layer_erosion(World& world, const PreparedStep& step, StepReport& report) {
    const auto bedrock = world.bedrock.values();
    const auto sediment = world.sediment.values();
    const auto h_up = step.after_uplift.values();
    const auto h = step.surface.values();
    const double rise_m = step.amounts.rise_m;
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    for (std::size_t k = 0; k < h.size(); ++k) {
        if (h[k] == h_up[k]) {
            continue;
        }
        const double error = sediment[k] == 0.0
                                 ? 0.0
                                 : half_spacing(h_up[k]) +
                                       half_spacing(std::abs(h_up[k]) + rise_m) +
                                       half_spacing(bedrock[k]);
        rounding_m += detail::split_into_layers(bedrock[k], sediment[k], h_up[k], h[k], error);
    }
    const double dx = world.bedrock.dx();
    report.rounding_m3 += rounding_m * (dx * dx);
}

// ONE DIFFUSION of the ground, and its changes into the layers.
void apply_diffusion(World& world, PreparedStep& step, StepReport& report) {
    const auto bedrock = world.bedrock.values();
    const auto sediment = world.sediment.values();
    const auto h = step.surface.values();
    for (std::size_t k = 0; k < h.size(); ++k) {
        h[k] = bedrock[k] + sediment[k];
    }
    const DiffusionReport diffused =
        diffuse_hillslope(step.surface, step.fill(), step.amounts.d_dt_m2, step.space, &step.lakes,
                          &step.mouths);
    double rounding_m = 0.0;
    for (std::size_t k = 0; k < h.size(); ++k) {
        const double before = bedrock[k] + sediment[k];
        if (h[k] == before) {
            continue;
        }
        rounding_m += half_spacing(h[k] - before) +
                      detail::split_into_layers(bedrock[k], sediment[k], before, h[k],
                                                half_spacing(before));
    }
    const double dx = world.bedrock.dx();
    report.diffusion_in_m3 = diffused.in_m3;
    report.diffusion_out_m3 = diffused.out_m3;
    report.rounding_m3 += diffused.rounding_m3 + rounding_m * (dx * dx);
    report.substeps = diffused.substeps;
}

// The landslides of the ground as it now is (sim/landslides.hpp).
void apply_landslides(World& world, PreparedStep& step, const LandslideConfig& landslides,
                      StepReport& report) {
    const LandslideReport slid =
        collapse_slopes(world.bedrock, world.sediment, step.fill(), landslides,
                        step.k_factor.values(), step.slides, &step.lakes, &step.mouths);
    report.slide_cut_m3 = slid.cut_m3;
    report.slide_deposited_m3 = slid.deposited_m3;
    report.slide_lake_m3 = slid.lake_m3;
    report.slide_out_m3 = slid.out_m3;
    report.rounding_m3 += slid.rounding_m3;
    report.slide_sweeps = slid.sweeps;
    report.slid_cells = slid.cut_cells;
    report.slide_left_over_m = slid.left_over_m;
}

// What the lakes keep of the river's flux, of creep and of debris, into their sediment.
void apply_lakes(World& world, const PreparedStep& step, StepReport& report) {
    const LakeFill filled = fill_lakes(step.lakes, world.bedrock, world.sediment);
    report.lake_river_m3 = filled.river_m3;
    report.lake_creep_m3 = filled.creep_m3;
    report.full_lakes = filled.full_groups;
    report.diffusion_out_m3 += filled.excess_m3;
    report.rounding_m3 += filled.rounding_m3;
}

// What rivers, creep and slides brought to the sea, into its sediment
// (sim/deltas.hpp).
void apply_deltas(World& world, PreparedStep& step, const BoundaryConfig& boundary,
                  const DeltaConfig& delta, StepReport& report) {
    const DeltaFill filled = fill_deltas(step.mouths, step.fill(), boundary, delta,
                                         world.bedrock, world.sediment);
    report.delta_m3 = filled.placed_m3;
    report.delta_export_m3 = filled.export_m3;
    // The ledger takes what the fans keep off its outputs, so its terms there
    // no longer all have one sign: their own rounding is added here.
    report.rounding_m3 += filled.rounding_m3;
    if (filled.placed_m3 != 0.0) {
        report.rounding_m3 +=
            4.0 * unit_roundoff *
            (std::abs(report.delivered_m3) + std::abs(report.diffusion_out_m3) +
             std::abs(report.slide_out_m3) + std::abs(filled.placed_m3));
    }
}

// Uplift, erosion, diffusion, landslides, lakes and deltas. The erosion is solved
// first, on working space, since it alone can still throw: after it, nothing does.
StepReport apply_step(World& world, PreparedStep& step, const BoundaryConfig& boundary,
                      const ErosionConfig& erosion, const DeltaConfig& delta,
                      const LandslideConfig& landslides, std::vector<Timing>& timings) {
    StepReport report;
    const CellRise rise(step.amounts.rise_m, world.uplift_factor, step.fill());
    if (step.amounts.erodes()) {
        const ScopedTimer timer("erosion", timings);
        // The layers are still those of the step's start: they change later.
        solve_erosion(step, world, rise, erosion, report);
    }
    {
        const ScopedTimer timer("uplift", timings);
        apply_uplift(world.bedrock, world.geology, rise, report);
    }
    if (step.amounts.erodes()) {
        const ScopedTimer timer("layers", timings);
        layer_erosion(world, step, report);
    }
    if (step.amounts.diffuses()) {
        const ScopedTimer timer("diffusion", timings);
        apply_diffusion(world, step, report);
    }
    if (step.amounts.slides) {
        const ScopedTimer timer("landslides", timings);
        apply_landslides(world, step, landslides, report);
    }
    if (!step.lakes.empty()) {
        const ScopedTimer timer("lakes", timings);
        apply_lakes(world, step, report);
    }
    if (step.amounts.moves()) {
        const ScopedTimer timer("deltas", timings);
        apply_deltas(world, step, boundary, delta, report);
    }
    return report;
}

}  // namespace

StepReport advance(World& world, const BoundaryConfig& boundary, const ErosionConfig& erosion,
                   const HillslopeConfig& hillslope, const DeltaConfig& delta,
                   const LandslideConfig& landslides, double dt_s, std::vector<Timing>& timings,
                   const GroundWater* water) {
    PreparedStep step = prepare_step(world, boundary, erosion, hillslope, delta, landslides, dt_s,
                                     water, timings);
    // Only the erosion's passes can still throw, before anything has changed, so
    // the world is changed whole or not at all.
    const StepReport report =
        apply_step(world, step, boundary, erosion, delta, landslides, timings);
    world.time_s += dt_s;
    return report;
}

bool RunResult::rock_balances() const { return std::abs(rock.residual()) <= rock_limit_m3; }

RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary,
              const ErosionConfig& erosion, const HillslopeConfig& hillslope,
              const DeltaConfig& delta, const LandslideConfig& landslides, double dt_s,
              std::int64_t steps, const GroundWater* water) {
    if (steps < 0) {
        throw std::invalid_argument("run: the number of steps must not be negative");
    }
    RunResult result;
    result.timings = {{"fill", 0.0},    {"routing", 0.0}, {"drainage", 0.0}, {"uplift", 0.0},
                      {"erosion", 0.0}, {"layers", 0.0},  {"diffusion", 0.0},
                      {"landslides", 0.0}, {"lakes", 0.0}, {"deltas", 0.0}};
    const double storage_start = rock_storage_m3(world);
    result.rock.storage_start.add(storage_start);

    CompensatedSum rounding_m3;
    std::vector<Timing> step_timings;
    for (std::int64_t n = 0; n < steps; ++n) {
        commands.apply_due(world.forcing, world.time_s, dt_s);
        step_timings.clear();
        // The water handed in is of the first step's ground only.
        const StepReport step = advance(world, boundary, erosion, hillslope, delta, landslides,
                                        dt_s, step_timings, std::exchange(water, nullptr));
        result.rock.inputs.add(step.uplift_m3);
        result.rock.inputs.add(step.diffusion_in_m3);
        result.rock.outputs.add(step.delivered_m3);
        result.rock.outputs.add(step.diffusion_out_m3);
        result.rock.outputs.add(step.slide_out_m3);
        result.slide_cut_m3.add(step.slide_cut_m3);
        result.slide_deposited_m3.add(step.slide_deposited_m3);
        result.slide_lake_m3.add(step.slide_lake_m3);
        result.slide_out_m3.add(step.slide_out_m3);
        result.slide_sweeps += step.slide_sweeps;
        result.most_slide_sweeps = std::max(result.most_slide_sweeps, step.slide_sweeps);
        result.slid_cells += step.slid_cells;
        result.slide_left_over_m = std::max(result.slide_left_over_m, step.slide_left_over_m);
        result.rock.outputs.add(-step.delta_m3);  // what the sea kept did not leave
        result.delta_m3.add(step.delta_m3);
        result.delta_export_m3.add(step.delta_export_m3);
        result.uplift_m3.add(step.uplift_m3);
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
