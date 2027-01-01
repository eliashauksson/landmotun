#include "sim/step_checks.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

#include "core/units.hpp"
#include "sim/cell_loops.hpp"
#include "sim/diffusion.hpp"
#include "sim/geology.hpp"

namespace lm::detail {

namespace {

// erosion's values, from k to gravel_scale_m.
void check_erosion_config(const ErosionConfig& erosion) {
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
}

void check_delta_config(const DeltaConfig& delta) {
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
}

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

}  // namespace

StepAmounts check_step_amounts(const World& world, const Processes& processes, double dt_s) {
    const ErosionConfig& erosion = processes.erosion;
    if (!(std::isfinite(dt_s) && dt_s > 0.0)) {
        throw std::invalid_argument("advance: the step length must be finite and positive");
    }
    check_forcing(world.forcing);
    check_sea(world);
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
    check_erosion_config(erosion);
    amounts.k_dt = erosion.k * (dt_s / seconds_per_year);
    amounts.k_dt_sediment = erosion.k_sediment * (dt_s / seconds_per_year);
    if (!(std::isfinite(amounts.k_dt) && std::isfinite(amounts.k_dt_sediment))) {
        throw std::invalid_argument("advance: erosion in one step is not finite");
    }
    if (erosion.keeps_gravel() && erosion.carries_load() && !(amounts.k_dt_sediment > 0.0)) {
        throw std::invalid_argument("advance: a gravel cover needs k_sediment above 0");
    }
    check_delta_config(processes.delta);
    const double diffusivity = processes.hillslope.diffusivity_m2_per_yr;
    if (!(std::isfinite(diffusivity) && diffusivity >= 0.0)) {
        throw std::invalid_argument(
            "advance: the hillslope diffusivity must be finite and at least 0");
    }
    amounts.d_dt_m2 = diffusivity * (dt_s / seconds_per_year);
    if (amounts.diffuses()) {
        // Refuses too many substeps, or a D * dt not finite.
        diffusion_substeps(amounts.d_dt_m2, bedrock.dx());
    }
    check_landslides(processes.landslides);
    check_floor_law(processes.floors);
    amounts.slides = processes.landslides.on();
    return amounts;
}

void check_sediment(const Field2D<double>& sediment) {
    const auto thickness = sediment.values();
    each_cell(thickness.size(), [&](std::size_t k) {
        if (!(std::isfinite(thickness[k]) && thickness[k] >= 0.0)) {
            throw std::invalid_argument("advance: sediment must be finite and at least 0");
        }
    });
}

double largest_height_after_uplift(const World& world, double rise_m) {
    const auto bedrock = world.bedrock.values();
    const auto sediment = world.sediment.values();
    const double largest_m = largest_of(
        bedrock.size(), [&](std::size_t k) { return std::abs(bedrock[k] + sediment[k]); });
    return largest_m + rise_m;
}

// F grows with the area and with 1 / d, and the heights stay within the largest
// one, so if the biggest F is safe, so is every cell.
void check_erosion_overflow(const Field2D<double>& area_m2, const ErosionConfig& erosion,
                            double k_dt, double largest_height_m) {
    const auto areas = area_m2.values();
    const double largest_area_m2 = largest_of(areas.size(), [&](std::size_t k) { return areas[k]; });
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

}  // namespace lm::detail
