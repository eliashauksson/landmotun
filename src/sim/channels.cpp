#include "sim/channels.hpp"

#include <algorithm>
#include <stdexcept>

#include "sim/cell_loops.hpp"
#include "sim/flux_walk.hpp"

namespace lm {

RiverCells find_river_cells(const DepressionFill& fill, const Field2D<double>& area_m2,
                            double channel_area_m2) {
    if (!(same_grid(fill.base_level, area_m2) && same_grid(fill.lake_depth, area_m2))) {
        throw std::invalid_argument("find_river_cells: the layers are on different grids");
    }
    const auto area = area_m2.values();
    RiverCells out;
    out.river.resize(area.size());
    const auto [rivers, hillsides] =
        detail::sum_cells<2>(area.size(), [&](std::size_t c, auto& sum) {
            if (!fill.holds_level(c)) {
                const bool river = area[c] >= channel_area_m2;
                out.river[c] = river ? 1 : 0;
                sum[river ? 0 : 1].add(1.0);
            }
        });
    out.rivers = static_cast<std::size_t>(rivers);
    out.hillsides = static_cast<std::size_t>(hillsides);
    return out;
}

// ROUNDING: one term a cell, and three at an exit. What a group took: one.
PassingSpace::PassingSpace(const FlowRouting& routing, const LakeGroups& lakes)
    : rounding(routing, lakes, 1, 3), taken(routing, lakes, 0, 1) {}

PassedDown pass_down(const HandOver& hand_over, const FlowRouting& routing, LakeGroups& lakes,
                     RiverMouths& mouths, std::span<double> q, PassingSpace& space,
                     double dx_m) {
    const auto receiver = routing.receiver.values();
    detail::start_flux(lakes, q);
    for_stack_pieces(routing, [&](std::size_t i, std::span<const std::uint32_t> piece) {
        detail::WalkTerms::Writer rounding(space.rounding, i);
        detail::WalkTerms::Writer lake_taken(space.taken, i);
        for (auto it = piece.rbegin(); it != piece.rend(); ++it) {
            detail::pass_flux_on(
                receiver, *it, lakes, q,
                [&hand_over](std::uint32_t c) { return hand_over.handed[c]; },
                [&](std::size_t g) {
                    const double left = lakes.capacity[g] - lakes.river[g];
                    rounding.add(half_spacing(left));
                    return left;
                },
                [&](std::size_t g, double taken) {
                    const double river = lakes.river[g] + taken;
                    lakes.river[g] = std::min(lakes.capacity[g], river);
                    rounding.add(half_spacing(river));
                    lake_taken.add(taken);
                },
                [&rounding](double out, double sum) {
                    rounding.add(half_spacing(out) + half_spacing(sum));
                });
        }
    });
    double rounding_m = hand_over.rounding_m;  // a bound, so a plain sum is enough
    space.rounding.add_in_walk_order([&rounding_m](double term) { rounding_m += term; });
    CompensatedSum lake_m;
    space.taken.add_in_walk_order([&lake_m](double taken) { lake_m.add(taken); });
    CompensatedSum out_m;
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
