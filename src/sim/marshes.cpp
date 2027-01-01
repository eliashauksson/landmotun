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
                       std::vector<std::uint32_t>& low) {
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

    detail::find_cells(loose.size(), low, [&](std::size_t k) { return need(k) > 0.0; });
    // One sum over all cells, since it says how much each of them gets.
    CompensatedSum needs_m;
    for (const std::uint32_t k : low) {
        needs_m.add(need(k));
    }
    if (!(needs_m.value() > 0.0)) {
        return {};
    }
    const double part = std::min(1.0, mud_m / needs_m.value());

    // A need is that of its cell alone, so it is still the one of the first walk.
    CompensatedSum placed_m;
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    for (const std::uint32_t k : low) {
        const double d = part * need(k);
        if (d > 0.0) {
            loose[k] = loose[k] + d;
            placed_m.add(d);
            rounding_m += half_spacing(loose[k]);
        }
    }
    const double dx2 = bedrock.dx() * bedrock.dx();
    return {.placed_m3 = placed_m.value() * dx2, .rounding_m3 = rounding_m * dx2};
}

}  // namespace lm
