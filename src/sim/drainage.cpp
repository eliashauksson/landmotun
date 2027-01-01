#include "sim/drainage.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>

#include "core/parallel.hpp"
#include "core/units.hpp"
#include "sim/cell_loops.hpp"
#include "sim/world.hpp"

namespace lm {

Drainage accumulate_drainage(const FlowRouting& routing, const DepressionFill& fill,
                             double rain_m_per_yr) {
    const Field2D<std::uint32_t>& receivers = routing.receiver;
    const int nx = receivers.nx();
    const int ny = receivers.ny();
    const double dx = receivers.dx();
    const double x0 = receivers.origin_x();
    const double y0 = receivers.origin_y();

    if (receivers.empty()) {
        throw std::invalid_argument("accumulate_drainage: the routing is empty");
    }
    // A count can reach the number of cells.
    if (receivers.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("accumulate_drainage: the grid has too many cells");
    }
    if (routing.stack.size() != receivers.size()) {
        throw std::invalid_argument("accumulate_drainage: the stack does not have every cell");
    }
    if (!same_grid(fill.sea, receivers)) {
        throw std::invalid_argument("accumulate_drainage: the fill is not on the routing's grid");
    }
    if (!(std::isfinite(rain_m_per_yr) && rain_m_per_yr >= 0.0)) {
        throw std::invalid_argument(
            "accumulate_drainage: the rain rate must be finite and at least 0");
    }

    Drainage result;
    result.upstream_cells = Field2D<std::uint32_t>(nx, ny, dx, x0, y0, 1);
    const auto receiver = receivers.values();
    const auto count = result.upstream_cells.values();
    // Backwards, every cell comes before its receiver, so its count is complete
    // when it is passed on.
    for_stack_pieces(routing, [&](std::size_t, std::span<const std::uint32_t> piece) {
        for (auto it = piece.rbegin(); it != piece.rend(); ++it) {
            const std::uint32_t k = *it;
            if (receiver[k] != k) {
                count[receiver[k]] += count[k];
            }
        }
    });

    const double cell_m2 = dx * dx;
    const double rain_m_per_s = rain_m_per_yr / seconds_per_year;
    result.area_m2 = Field2D<double>(nx, ny, dx, x0, y0);
    result.discharge_m3_s = Field2D<double>(nx, ny, dx, x0, y0);
    const auto area = result.area_m2.values();
    const auto discharge = result.discharge_m3_s.values();
    parallel_for(receivers.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            area[k] = static_cast<double>(count[k]) * cell_m2;
            discharge[k] = area[k] * rain_m_per_s;
        }
    });
    const auto sea = fill.sea.values();
    const auto sums = detail::sum_cells<4>(receivers.size(), [&](std::size_t k, auto& sum) {
        sum[0].add(rain_m_per_s * cell_m2);
        if (receiver[k] == k) {
            sum[1].add(discharge[k]);
            sum[sea[k] != 0 ? 2 : 3].add(discharge[k]);
        }
    });
    result.water.inputs.add(sums[0]);
    result.water.outputs.add(sums[1]);
    result.to_sea_m3_s = sums[2];
    result.off_edges_m3_s = sums[3];
    return result;
}

GroundWater ground_water(const Field2D<double>& ground, const BoundaryConfig& boundary,
                         double level_m, double rain_m_per_yr, std::vector<Timing>& timings) {
    FilledAndRouted routed = fill_and_route(ground, boundary, level_m, timings);
    const ScopedTimer timer("drainage", timings);
    Drainage drainage = accumulate_drainage(routed.routing, routed.fill, rain_m_per_yr);
    return {boundary, rain_m_per_yr, std::move(routed.fill), std::move(routed.routing),
            std::move(drainage)};
}

GroundWater water_of(const World& world, const Field2D<double>& ground,
                     const BoundaryConfig& boundary, std::vector<Timing>& timings) {
    return ground_water(ground, boundary, sea_level_at(world.sea, world.time_s),
                        world.forcing.rain_m_per_yr, timings);
}

void add_drainage_fields(Snapshot& snapshot, const Drainage& drainage) {
    for (const Field2D<double>* field : {&drainage.area_m2, &drainage.discharge_m3_s}) {
        if (!(field->nx() == snapshot.nx && field->ny() == snapshot.ny &&
              field->dx() == snapshot.dx_m && field->origin_x() == snapshot.origin_x_m &&
              field->origin_y() == snapshot.origin_y_m)) {
            throw std::invalid_argument(
                "add_drainage_fields: the drainage is not on the snapshot's grid");
        }
    }
    snapshot.fields.push_back({"drainage_area_m2", drainage.area_m2});
    snapshot.fields.push_back({"discharge_m3_s", drainage.discharge_m3_s});
}

}  // namespace lm
