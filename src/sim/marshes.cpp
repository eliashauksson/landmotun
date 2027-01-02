#include "sim/marshes.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

#include "core/ledger.hpp"
#include "sim/cell_loops.hpp"

namespace lm {

MarshFill fill_marshes(const CellRise& rise, const DepressionFill& fill, double mud_m,
                       const Field2D<double>& bedrock, Field2D<double>& sediment,
                       LowGround& low) {
    if (!(same_grid(sediment, bedrock) && same_grid(fill.base_level, bedrock))) {
        throw std::invalid_argument("fill_marshes: the layers are on different grids");
    }
    if (!(std::isfinite(mud_m) && mud_m >= 0.0)) {
        throw std::invalid_argument("fill_marshes: the mud must be finite and 0 or more");
    }
    if (!(mud_m > 0.0)) {
        return {};
    }
    const auto base = fill.base_level.values();
    const auto rock = bedrock.values();
    const auto loose = sediment.values();
    const double top = fill.sea_level_m + marsh_height_m;
    const auto need = [&](std::size_t k) {
        if (base[k] != 0 || !(loose[k] >= marsh_least_sediment_m)) {
            return 0.0;
        }
        return std::max(std::min(-rise(k), top - (rock[k] + loose[k])), 0.0);
    };

    detail::find_cells(loose.size(), low.cells, [&](std::size_t k) { return need(k) > 0.0; });
    low.needs_m.resize(low.cells.size());
    detail::each_cell(low.cells.size(),
                      [&](std::size_t i) { low.needs_m[i] = need(low.cells[i]); });
    // One sum over all cells, since it says how much each of them gets.
    CompensatedSum needs_m;
    for (const double need_m : low.needs_m) {
        needs_m.add(need_m);
    }
    if (!(needs_m.value() > 0.0)) {
        return {};
    }
    const double part = std::min(1.0, mud_m / needs_m.value());

    const auto [placed_m, rounding_m] =
        detail::sum_cells<2>(low.cells.size(), [&](std::size_t i, auto& sum) {
            const double d = part * low.needs_m[i];
            if (d > 0.0) {
                double& sediment_m = loose[low.cells[i]];
                sediment_m = sediment_m + d;
                sum[0].add(d);
                sum[1].add(half_spacing(sediment_m));
            }
        });
    const double dx2 = bedrock.dx() * bedrock.dx();
    return {.placed_m3 = placed_m * dx2, .rounding_m3 = rounding_m * dx2};
}

}  // namespace lm
