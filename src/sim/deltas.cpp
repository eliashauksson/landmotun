#include "sim/deltas.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>

#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "sim/cell_loops.hpp"
#include "sim/neighbours.hpp"

namespace lm {

void RiverMouths::add(std::size_t cell, double v) {
    const auto found = std::lower_bound(cells.begin(), cells.end(), cell);
    if (found == cells.end() || *found != cell) {
        return;
    }
    double& volume = volume_m[static_cast<std::size_t>(found - cells.begin())];
    volume += v;
    rounding_m += half_spacing(volume);
}

RiverMouths find_river_mouths(const DepressionFill& fill, const BoundaryConfig& boundary,
                              bool sea_rises) {
    const int nx = fill.sea.nx();
    const int ny = fill.sea.ny();
    if (fill.sea.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("find_river_mouths: too many cells");
    }
    const auto sea = fill.sea.values();
    RiverMouths mouths;
    const auto [sea_cells] = detail::sum_cells<1>(
        sea.size(), [&](std::size_t k, auto& sum) { sum[0].add(sea[k] != 0 ? 1.0 : 0.0); });
    detail::find_cells(sea.size(), mouths.cells, [&](std::size_t k) {
        if (sea[k] == 0) {
            return false;
        }
        const auto c = static_cast<std::uint32_t>(k);
        bool coast = false;
        detail::for_neighbours(c, nx, ny,
                               [&](std::uint32_t nb) { coast = coast || sea[nb] == 0; });
        return coast && !is_outlet_cell(nx, ny, c, boundary);
    });
    mouths.volume_m.assign(mouths.cells.size(), 0.0);
    mouths.sea_rises = sea_rises;
    fill_values(mouths.space.marks, sea.size(), std::uint16_t{0});
    // A fan covers sea cells, and with THE BACKFILL land too. Without a mouth there is none.
    mouths.space.fit(mouths.cells.empty() ? 0
                     : sea_rises          ? sea.size()
                                          : static_cast<std::size_t>(sea_cells));
    mouths.space.order.reserve(mouths.cells.size());
    return mouths;
}

DeltaFill fill_deltas(RiverMouths& mouths, const DepressionFill& fill,
                      const BoundaryConfig& boundary, const DeltaConfig& delta,
                      const Field2D<double>& bedrock, Field2D<double>& sediment,
                      const Field2D<double>* offsets) {
    if (!(same_grid(sediment, bedrock) && same_grid(fill.sea, bedrock) &&
          (offsets == nullptr || same_grid(*offsets, bedrock)) &&
          mouths.space.marks.size() == bedrock.size())) {
        throw std::invalid_argument("fill_deltas: the layers are on different grids");
    }
    if (!(std::isfinite(delta.topset_slope) && delta.topset_slope > 0.0 &&
          std::isfinite(delta.foreset_slope) && delta.foreset_slope > 0.0)) {
        throw std::invalid_argument("fill_deltas: the slopes must be finite and positive");
    }
    if (!(std::isfinite(delta.roughness) && delta.roughness >= 0.0)) {
        throw std::invalid_argument("fill_deltas: the roughness must be finite and 0 or more");
    }
    if (!(delta.kept_share >= 0.0 && delta.kept_share <= 1.0)) {
        throw std::invalid_argument("fill_deltas: the kept share must be 0 to 1");
    }
    std::vector<std::size_t>& order = mouths.space.order;
    order.clear();
    for (std::size_t k = 0; k < mouths.cells.size(); ++k) {
        if (mouths.volume_m[k] > 0.0) {
            order.push_back(k);
        }
    }
    // The cells are in increasing index, so ties are taken in that order. Not
    // std::stable_sort, which may allocate.
    std::sort(order.begin(), order.end(), [&mouths](std::size_t a, std::size_t b) {
        const double va = mouths.volume_m[a];
        const double vb = mouths.volume_m[b];
        return va > vb || (va == vb && a < b);
    });

    FanTotals totals;
    totals.rounding_m = mouths.rounding_m;
    FanSpace& space = mouths.space;
    Fan fan(fill, boundary, delta, bedrock, sediment, offsets, mouths.sea_rises, space);
    // SIDE BY SIDE (sim/fan.hpp). A lane takes every 16th source, as the largest come first.
    for (std::size_t first = 0; first < order.size(); first += FanSpace::batch) {
        const auto sources = std::span(order).subspan(
            first, std::min(FanSpace::batch, order.size() - first));
        parallel_for(FanSpace::lane_count, 1, [&](std::size_t lane, std::size_t) {
            Fan ahead = fan;
            ahead.use_lane(lane);
            space.lanes[lane].clear();
            for (std::size_t i = lane; i < sources.size(); i += FanSpace::lane_count) {
                const std::size_t k = sources[i];
                space.grown[i] = ahead.grow_ahead(mouths.cells[k], mouths.volume_m[k]);
            }
        });
        for (std::size_t i = 0; i < sources.size(); ++i) {
            const std::size_t k = sources[i];
            fan.place_grown(mouths.cells[k], mouths.volume_m[k], space.grown[i],
                            space.lanes[i % FanSpace::lane_count], totals);
        }
        fan.end_batch();
    }
    const double dx2 = bedrock.dx() * bedrock.dx();
    return {.placed_m3 = totals.placed_m.value() * dx2,
            .export_m3 = totals.export_m.value() * dx2,
            .bypass_m = totals.bypass_m.value(),
            .bypass_m3 = totals.bypass_m.value() * dx2,
            .rounding_m3 = totals.rounding_m * dx2,
            .sources = order.size(),
            .shut_in = totals.shut_in,
            .largest_rest = totals.largest_rest};
}

}  // namespace lm
