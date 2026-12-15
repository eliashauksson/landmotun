#include "sim/channels.hpp"

#include <algorithm>
#include <stdexcept>

#include "sim/flux_walk.hpp"

namespace lm {

std::vector<std::uint8_t> find_river_cells(const DepressionFill& fill,
                                           const Field2D<double>& area_m2,
                                           double channel_area_m2) {
    if (!(same_grid(fill.base_level, area_m2) && same_grid(fill.lake_depth, area_m2))) {
        throw std::invalid_argument("find_river_cells: the layers are on different grids");
    }
    const auto area = area_m2.values();
    std::vector<std::uint8_t> river(area.size());
    for (std::size_t c = 0; c < river.size(); ++c) {
        river[c] = !fill.holds_level(c) && area[c] >= channel_area_m2 ? 1 : 0;
    }
    return river;
}

PassedDown pass_down(const HandOver& hand_over, const FlowRouting& routing, LakeGroups& lakes,
                     RiverMouths& mouths, std::span<double> q, double dx_m) {
    CompensatedSum lake_m;
    double rounding_m = hand_over.rounding_m;  // a bound, so a plain sum is enough
    detail::walk_flux(
        routing, lakes, q, [&hand_over](std::uint32_t c) { return hand_over.handed[c]; },
        [&](std::size_t g, double pending) {
            const double left = lakes.capacity[g] - lakes.river[g];
            const double taken = std::min(std::max(pending, 0.0), left);
            const double river = lakes.river[g] + taken;
            lakes.river[g] = std::min(lakes.capacity[g], river);
            rounding_m += half_spacing(left) + half_spacing(river);
            lake_m.add(taken);
            return taken;
        },
        [&rounding_m](double out, double sum) {
            rounding_m += half_spacing(out) + half_spacing(sum);
        });
    CompensatedSum out_m;
    const auto receiver = routing.receiver.values();
    for (std::size_t c = 0; c < q.size(); ++c) {
        if (receiver[c] == c) {
            out_m.add(q[c]);
        }
    }
    for (const std::uint32_t c : mouths.cells) {
        if (q[c] != 0.0) {
            mouths.add(c, q[c]);
        }
    }
    const double dx2 = dx_m * dx_m;
    return {lake_m.value() * dx2, out_m.value() * dx2, rounding_m * dx2};
}

}  // namespace lm
