#include "sim/evolution.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

#include "core/units.hpp"
#include "sim/channels.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/diffusion.hpp"
#include "sim/drainage.hpp"
#include "sim/floors.hpp"
#include "sim/flow.hpp"
#include "sim/geology.hpp"
#include "sim/lakes.hpp"
#include "sim/landslides.hpp"
#include "sim/layers.hpp"
#include "sim/uplift.hpp"

namespace lm {

namespace {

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

void check_floor_law(const ValleyFloorConfig& floors) {
    for (const double rate : {floors.soft_rate_per_yr, floors.hard_rate_per_yr}) {
        if (!(rate >= 0.0 && rate <= max_floor_rate_per_yr)) {
            static_assert(max_floor_rate_per_yr == 1e-6, "the message states it");
            throw std::invalid_argument("advance: the valley floors' rates must be 0 to 1e-6");
        }
    }
    if ((floors.soft_rate_per_yr > 0.0) != (floors.hard_rate_per_yr > 0.0)) {
        throw std::invalid_argument(
            "advance: the valley floors' rates must both be 0 or both be above 0");
    }
    if (floors.on() && !(floors.belt_depths > 0.0 && floors.belt_depths <= max_belt_depths)) {
        static_assert(max_belt_depths == 5000.0, "the message states it");
        throw std::invalid_argument(
            "advance: the valley floors' belt_depths must be above 0, at most 5000");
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
    if (!(std::isfinite(erosion.channel_area_m2) && erosion.channel_area_m2 >= 0.0)) {
        throw std::invalid_argument(
            "advance: erosion channel_area_m2 must be finite and at least 0");
    }
    if (!(erosion.gravel_scale_m >= 0.0 && erosion.gravel_scale_m <= max_gravel_scale_m)) {
        static_assert(max_gravel_scale_m == 100.0, "the message states it");
        throw std::invalid_argument("advance: erosion gravel_scale_m must be between 0 and 100");
    }
    amounts.k_dt = erosion.k * (dt_s / seconds_per_year);
    amounts.k_dt_sediment = erosion.k_sediment * (dt_s / seconds_per_year);
    if (!(std::isfinite(amounts.k_dt) && std::isfinite(amounts.k_dt_sediment))) {
        throw std::invalid_argument("advance: erosion in one step is not finite");
    }
    if (erosion.keeps_gravel() && erosion.carries_load() && !(amounts.k_dt_sediment > 0.0)) {
        throw std::invalid_argument("advance: a gravel cover needs k_sediment above 0");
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
    if (!(delta.roughness >= 0.0 && delta.roughness <= max_delta_roughness)) {
        static_assert(max_delta_roughness == 10.0, "the message states it");
        throw std::invalid_argument("advance: the delta roughness must be 0 to 10");
    }
    if (!(delta.kept_share >= 0.0 && delta.kept_share <= 1.0)) {
        throw std::invalid_argument("advance: the delta kept share must be 0 to 1");
    }
    if (!(delta.lake_topset_slope >= 0.0 && delta.lake_topset_slope <= max_topset_slope)) {
        static_assert(max_topset_slope == 1.0, "the message states it");
        throw std::invalid_argument("advance: the lakes' topset slope must be 0 to 1");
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

// A step ready for apply_step: its amounts, the water of its start and the working
// space.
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
    Field2D<double> after_uplift;  // only if erosion runs; then what PASSING DOWN takes
                                   // (with THE LOAD made only by hillsides_first)
    Field2D<double> k_factor;      // only if landslides run on rock layers
    std::vector<double> space;  // the erosion's q_in, then the diffusion's, then pass_down's
    RiverCells river_cells;  // empty in a step that does not tell them apart
    bool carries_load = false;  // THE LOAD (sim/channels.hpp)
    std::optional<FloorLaw> floor_law;  // only in a step with VALLEY FLOORS (sim/floors.hpp)
    FloorCells floors;  // of that step; the covered ones are river cells in river_cells too
    std::vector<double> rock_cut;  // m; only in A STEP WITH COVER (sim/erosion.hpp)
    std::optional<PassingSpace> passing;  // only for PASSING DOWN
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

// Step 0, with every refusal but those of apply_step. Changes nothing in the world.
PreparedStep prepare_step(const World& world, const BoundaryConfig& boundary,
                          const Processes& processes, double dt_s, const GroundWater* water,
                          std::vector<Timing>& timings) {
    const ErosionConfig& erosion = processes.erosion;
    // All but the water, which has stages of its own, so in two parts.
    std::optional<ScopedTimer> timer(std::in_place, "setup", timings);
    PreparedStep step;
    step.amounts =
        check_step_amounts(world, erosion, processes.hillslope, processes.delta, dt_s);
    check_landslides(processes.landslides);
    check_floor_law(processes.floors);
    step.amounts.slides = processes.landslides.on();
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
    // stop a step half done. (Some is allocated later, where it cannot either: see
    // rivers_first and hillsides_first.)
    if (moves) {
        step.surface = world.elevation();
        step.space.resize(world.bedrock.size());
    }
    if (step.amounts.slides) {
        step.slides = LandslideSpace(world.bedrock.size());
    }
    timer.reset();
    find_water(step, world, boundary, water, timings);
    timer.emplace("setup", timings);
    if (erodes) {
        // F grows with k, so the larger of the two materials' is enough. Rock
        // layers only lower bedrock's (a factor of at most 1). With deposition a
        // split's equivalent coefficient can be larger than this bound; if it
        // overflowed, the passes would refuse the height as not finite.
        check_erosion_overflow(step.drainage().area_m2, erosion,
                               std::max(step.amounts.k_dt, step.amounts.k_dt_sediment),
                               largest_height_m);
        if (erosion.channel_area_m2 > 0.0) {
            step.river_cells = find_river_cells(step.fill(), step.drainage().area_m2,
                                                erosion.channel_area_m2);
            step.carries_load = erosion.carries_load();
        }
        if (step.carries_load && processes.floors.on()) {
            timer.emplace("floors", timings);
            check_floor_fields(world);
            step.floor_law = {processes.floors, dt_s / seconds_per_year};
            step.floors = cover_floors(world.floor_width_m, step.fill(), step.routing(),
                                       step.drainage(), step.river_cells);
            timer.emplace("setup", timings);
        }
        if (!step.carries_load) {
            step.after_uplift = step.surface;
        }
    }
    if (step.amounts.slides) {
        step.k_factor = rock_k_factor(world.bedrock, world.geology);
    }
    // Refuses an uplift map on another grid, before anything is changed.
    const CellRise rise(step.amounts.rise_m, world.uplift_factor, step.fill());
    if (moves) {
        step.lakes = find_lake_groups(step.surface, step.fill(), step.routing(), rise);
        step.mouths = find_river_mouths(step.fill(), boundary);
        if (step.carries_load && processes.delta.lake_fans()) {
            make_room_for_fans(step.lakes, step.mouths.space);
        }
    }
    return step;
}

// ONE EROSION on the working surface. The world is not touched; its layers are
// still those of the step's start. handed is empty in a step without THE LOAD.
void solve_erosion(PreparedStep& step, const World& world, std::span<const double> handed,
                   const CellRise& rise, const ErosionConfig& erosion, StepReport& report) {
    const double rise_m = step.amounts.rise_m;
    if (rise_m != 0.0) {
        const auto h_up = step.after_uplift.values();
        for (std::size_t k = 0; k < h_up.size(); ++k) {
            h_up[k] += rise(k);  // 0 on a cell that does not rise
        }
    }
    const bool covered = step.floors.covered > 0;
    FloorDrainage owners;  // only here, as the passes are short of memory
    if (covered) {
        owners = owners_drainage(step.drainage(), step.floors, step.river_cells.river);
    }
    const ErosionReport eroded = erode_and_deposit(
        step.surface, step.after_uplift, world.sediment, step.fill(), step.routing(),
        covered ? owners.area_m2 : step.drainage().area_m2,
        covered ? owners.upstream_cells : step.drainage().upstream_cells,
        {.k_dt = step.amounts.k_dt, .m = erosion.m, .n = erosion.n, .g = erosion.g,
         .rise_m = rise_m, .k_dt_sediment = step.amounts.k_dt_sediment,
         .g_sediment = erosion.g_sediment, .geology = &world.geology,
         .bedrock = world.bedrock.values(), .handed = handed,
         .gravel_scale_m = step.rock_cut.empty() ? 0.0 : erosion.gravel_scale_m,
         .rock_cut = step.rock_cut},
        step.space, step.lakes, step.river_cells.river);
    // step.space holds the flux of the final heights, until it is used again.
    for (std::size_t i = 0; i < step.mouths.cells.size(); ++i) {
        const std::uint32_t c = step.mouths.cells[i];
        const double arrived = step.space[c];
        if (!step.carries_load) {
            step.mouths.volume_m[i] = arrived;  // the first, so no sum and no ROUNDING
        } else if (arrived != 0.0) {
            step.mouths.add(c, arrived);  // creep and slides are there already
        }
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
        const double rock_cut_m = step.rock_cut.empty() ? 0.0 : step.rock_cut[k];
        if (h[k] == h_up[k] && !(rock_cut_m > 0.0)) {
            continue;
        }
        const double error = sediment[k] == 0.0
                                 ? 0.0
                                 : half_spacing(h_up[k]) +
                                       half_spacing(std::abs(h_up[k]) + rise_m) +
                                       half_spacing(bedrock[k]);
        rounding_m +=
            rock_cut_m > 0.0
                ? detail::cut_into_layers(bedrock[k], sediment[k], h[k], rock_cut_m, error)
                : detail::split_into_layers(bedrock[k], sediment[k], h_up[k], h[k], error);
    }
    const double dx = world.bedrock.dx();
    report.rounding_m3 += rounding_m * (dx * dx);
}

// THE HAND-OVER of a step with river cells, into handed, which must be 0 in every cell.
HandOver start_hand_over(const PreparedStep& step, std::span<double> handed,
                         StepReport& report) {
    report.river_cells = step.river_cells.rivers;
    report.hillside_cells = step.river_cells.hillsides;
    report.floor_cells = step.floors.covered;
    return {step.river_cells.river, handed};
}

// ONE DIFFUSION of the ground, and its changes into the layers.
void apply_diffusion(World& world, PreparedStep& step, HandOver* hand_over, StepReport& report) {
    const auto bedrock = world.bedrock.values();
    const auto sediment = world.sediment.values();
    const auto h = step.surface.values();
    for (std::size_t k = 0; k < h.size(); ++k) {
        h[k] = bedrock[k] + sediment[k];
    }
    const DiffusionReport diffused =
        diffuse_hillslope(step.surface, step.fill(), step.amounts.d_dt_m2, step.space, &step.lakes,
                          &step.mouths, hand_over);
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
    report.handed_creep_m3 = diffused.handed_m3;
    report.rounding_m3 += diffused.rounding_m3 + rounding_m * (dx * dx);
    report.substeps = diffused.substeps;
}

// The landslides of the ground as it now is (sim/landslides.hpp).
void apply_landslides(World& world, PreparedStep& step, const LandslideConfig& landslides,
                      HandOver* hand_over, StepReport& report) {
    const LandslideReport slid =
        collapse_slopes(world.bedrock, world.sediment, step.fill(), landslides,
                        step.k_factor.values(), step.slides, &step.lakes, &step.mouths,
                        hand_over);
    report.slide_cut_m3 = slid.cut_m3;
    report.slide_deposited_m3 = slid.deposited_m3;
    report.slide_lake_m3 = slid.lake_m3;
    report.slide_out_m3 = slid.out_m3;
    report.handed_debris_m3 = slid.handed_m3;
    report.rounding_m3 += slid.rounding_m3;
    report.slide_sweeps = slid.sweeps;
    report.slid_cells = slid.cut_cells;
    report.slide_left_over_m = slid.left_over_m;
}

// PASSING DOWN of what creep and slides handed to the river cells (sim/channels.hpp).
void apply_hand_over(PreparedStep& step, const HandOver& hand_over, StepReport& report) {
    const PassedDown passed = pass_down(hand_over, step.routing(), step.lakes, step.mouths,
                                        step.space, *step.passing, step.surface.dx());
    report.handed_lake_m3 = passed.lake_m3;
    report.handed_out_m3 = passed.out_m3;
    report.rounding_m3 += passed.rounding_m3;
}

// What the lakes keep of the river's flux, of creep and of debris, into their sediment:
// with fans if prepare_step made room for them.
void apply_lakes(World& world, PreparedStep& step, const DeltaConfig& delta,
                 StepReport& report) {
    const LakeFanLaw fans{delta.lake_topset_slope, delta.foreset_slope, step.mouths.space};
    const LakeFill filled = fill_lakes(step.lakes, world.bedrock, world.sediment,
                                       step.lakes.has_fans() ? &fans : nullptr);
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
    report.delta_bypass_m3 = filled.bypass_m3;
    report.shut_in_fans = filled.shut_in;
    // The ledger takes what the fans keep off its outputs, so its terms there
    // no longer all have one sign: their own rounding is added here.
    report.rounding_m3 += filled.rounding_m3;
    if (filled.placed_m3 != 0.0) {
        report.rounding_m3 +=
            4.0 * unit_roundoff *
            (std::abs(report.delivered_m3) + std::abs(report.diffusion_out_m3) +
             std::abs(report.slide_out_m3) + std::abs(report.handed_out_m3) +
             std::abs(filled.placed_m3));
    }
}

// Creep, then landslides. hand_over is null in a step without river cells.
void move_hillsides(World& world, PreparedStep& step, const LandslideConfig& landslides,
                    HandOver* hand_over, StepReport& report, std::vector<Timing>& timings) {
    if (step.amounts.diffuses()) {
        const ScopedTimer timer("diffusion", timings);
        apply_diffusion(world, step, hand_over, report);
    }
    if (step.amounts.slides) {
        const ScopedTimer timer("landslides", timings);
        apply_landslides(world, step, landslides, hand_over, report);
    }
}

// Uplift, erosion, diffusion, landslides and PASSING DOWN: a step that does not carry
// THE LOAD. The erosion is solved first, on working space, since it and the space for
// the hand-over made after it can still throw: after them, nothing does.
void rivers_first(World& world, PreparedStep& step, const CellRise& rise,
                  const ErosionConfig& erosion, const LandslideConfig& landslides,
                  StepReport& report, std::vector<Timing>& timings) {
    const bool has_rivers = !step.river_cells.river.empty();
    if (step.amounts.erodes()) {
        const ScopedTimer timer("erosion", timings);
        // The layers are still those of the step's start: they change later.
        solve_erosion(step, world, {}, rise, erosion, report);
        if (has_rivers) {
            // Here and not in prepare_step: the erosion has freed as much by now.
            step.passing.emplace(step.routing(), step.lakes);
        }
    }
    {
        const ScopedTimer timer("uplift", timings);
        apply_uplift(world.bedrock, world.geology, rise, report);
    }
    if (step.amounts.erodes()) {
        const ScopedTimer timer("layers", timings);
        layer_erosion(world, step, report);
    }
    std::optional<HandOver> hand_over;
    if (has_rivers) {
        const ScopedTimer timer("handover", timings);
        // Nothing reads after_uplift once the erosion is in the layers.
        step.after_uplift.fill(0.0);
        hand_over = start_hand_over(step, step.after_uplift.values(), report);
    }
    move_hillsides(world, step, landslides, hand_over ? &*hand_over : nullptr, report, timings);
    if (hand_over) {
        const ScopedTimer timer("handover", timings);
        apply_hand_over(step, *hand_over, report);
    }
}

// Uplift, diffusion, landslides and erosion: a step that carries THE LOAD. The erosion
// can throw when the hillsides have moved, so they move in a copy of the layers. Until
// nothing can throw any more the world is that of the step's start, which the erosion
// reads.
void hillsides_first(World& world, PreparedStep& step, const CellRise& rise,
                     const ErosionConfig& erosion, const LandslideConfig& landslides,
                     StepReport& report, std::vector<Timing>& timings) {
    World moved;  // only its layers
    std::vector<double> handed;
    {
        const ScopedTimer timer("handover", timings);
        moved.bedrock = world.bedrock;
        moved.sediment = world.sediment;
        moved.geology = world.geology;
        handed.resize(world.bedrock.size(), 0.0);
    }
    HandOver hand_over = start_hand_over(step, handed, report);
    {
        const ScopedTimer timer("uplift", timings);
        apply_uplift(moved.bedrock, moved.geology, rise, report);
    }
    move_hillsides(moved, step, landslides, &hand_over, report, timings);
    {
        const ScopedTimer timer("erosion", timings);
        // The passes need the most memory, so what only landslides use goes first.
        step.slides = LandslideSpace();
        step.k_factor = Field2D<double>();
        step.surface = world.elevation();  // diffusion has used it
        step.after_uplift = step.surface;
        if (erosion.keeps_gravel()) {
            step.rock_cut.resize(step.surface.size(), 0.0);
        }
        solve_erosion(step, world, handed, rise, erosion, report);
    }
    const double dx = world.bedrock.dx();
    report.rounding_m3 += hand_over.rounding_m * (dx * dx);
    {
        const ScopedTimer timer("layers", timings);
        layer_erosion(moved, step, report);
    }
    if (step.floor_law) {
        const ScopedTimer timer("floors", timings);
        FloorWidths grown = grow_floors(
            *step.floor_law, world.floor_width_m, world.river_cut_m_per_yr,
            {step.surface, step.after_uplift, moved.bedrock, moved.sediment, moved.geology},
            step.fill(), step.routing(), step.drainage(), step.river_cells.river, step.floors);
        world.floor_width_m = std::move(grown.width_m);
        world.river_cut_m_per_yr = std::move(grown.cut_m_per_yr);
    }
    world.bedrock = std::move(moved.bedrock);
    world.sediment = std::move(moved.sediment);
    world.geology = std::move(moved.geology);
}

// Steps 2 to 4b.
StepReport apply_step(World& world, PreparedStep& step, const BoundaryConfig& boundary,
                      const ErosionConfig& erosion, const DeltaConfig& delta,
                      const LandslideConfig& landslides, std::vector<Timing>& timings) {
    StepReport report;
    const CellRise rise(step.amounts.rise_m, world.uplift_factor, step.fill());
    if (step.carries_load) {
        hillsides_first(world, step, rise, erosion, landslides, report, timings);
    } else {
        rivers_first(world, step, rise, erosion, landslides, report, timings);
    }
    if (!step.lakes.empty()) {
        const ScopedTimer timer("lakes", timings);
        apply_lakes(world, step, delta, report);
    }
    if (step.amounts.moves()) {
        const ScopedTimer timer("deltas", timings);
        apply_deltas(world, step, boundary, delta, report);
    }
    return report;
}

}  // namespace

StepReport advance(World& world, const BoundaryConfig& boundary, const Processes& processes,
                   double dt_s, std::vector<Timing>& timings, const GroundWater* water) {
    PreparedStep step = prepare_step(world, boundary, processes, dt_s, water, timings);
    // The world is changed whole or not at all: see rivers_first and hillsides_first.
    const StepReport report = apply_step(world, step, boundary, processes.erosion,
                                         processes.delta, processes.landslides, timings);
    world.time_s += dt_s;
    return report;
}

}  // namespace lm
