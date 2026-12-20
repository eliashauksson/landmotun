#include "detail/flow_base.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "detail/ground.hpp"

namespace lm {
namespace {

double flow_say(double area_m2, double cell_m2) {
    return smooth_step(
        std::clamp((area_m2 / cell_m2 - 1.0) / (flow_full_cells - 1.0), 0.0, 1.0));
}

double stream_share(double area_m2) {
    // Most cells are outside the two areas, and the logarithm is slow.
    if (area_m2 <= stream_least_area_m2) {
        return 0.0;
    }
    if (area_m2 >= stream_full_area_m2) {
        return 1.0;
    }
    return smooth_step(std::log(area_m2 / stream_least_area_m2) /
                       std::log(stream_full_area_m2 / stream_least_area_m2));
}

}  // namespace

FlowLinks::FlowLinks(const DetailSource& source, const Field2D<double>& water, CellIndex first)
    : first_(first) {
    if (source.receiver == nullptr) {
        return;
    }
    const Field2D<double>& ground = *source.ground;
    const double cell_m2 = ground.dx() * ground.dx();
    diagonals_ = Field2D<Diagonals>(water.nx(), water.ny(), water.dx());
    Field2D<double> streams(water.nx(), water.ny(), water.dx());  // of every cell
    for (int j = 0; j < water.ny(); ++j) {
        for (int i = 0; i < water.nx(); ++i) {
            if (water(i, j) == 0.0) {
                const double area_m2 =
                    source.area_m2->values()[ground.index(first.i + i, first.j + j)];
                streams(i, j) = std::min(stream_share(area_m2), flow_say(area_m2, cell_m2));
            }
        }
    }
    for (int j = 0; j < water.ny(); ++j) {
        for (int i = 0; i < water.nx(); ++i) {
            const std::size_t k = ground.index(first.i + i, first.j + j);
            const CellIndex receiver = cell_of(source, source.receiver->values()[k]);
            const CellIndex to{receiver.i - first.i, receiver.j - first.j};
            const CellIndex along{to.i - i, to.j - j};
            if (water(i, j) != 0.0 || along == CellIndex{0, 0} || !water.in_bounds(to.i, to.j)) {
                continue;
            }
            if (along.i != 0 && along.j != 0) {
                Diagonals& square = diagonals_(std::min(i, to.i), std::min(j, to.j));
                double& most = along.i == along.j ? square.slash : square.back;
                most = std::max(most, flow_say(source.area_m2->values()[k], cell_m2));
            }
            const double stream = streams(i, j);
            const double next = water(to.i, to.j) != 0.0 ? stream : streams(to.i, to.j);
            if (stream > 0.0 || next > 0.0) {
                const vec2 step{static_cast<double>(along.i), static_cast<double>(along.j)};
                streams_.push_back({.start = {static_cast<double>(first.i + i),
                                              static_cast<double>(first.j + j)},
                                    .along = step,
                                    .per_length_squared =
                                        1.0 / (step.x * step.x + step.y * step.y),
                                    .stream = stream,
                                    .stream_change = next - stream});
            }
        }
    }
    if (streams_.empty()) {
        return;
    }
    // Calls visit(n, k) for every cell n of the box with a nearest point that link k rounds.
    // Those are within stream_reach s(t) of the link, and within half a diagonal of the centre.
    const auto for_reached = [&](auto visit) {
        for (std::size_t k = 0; k < streams_.size(); ++k) {
            const Stream& link = streams_[k];
            const double most = std::max(link.stream, link.stream + link.stream_change);
            const double reach = stream_reach * most + std::numbers::sqrt2 / 2.0;
            const CellIndex from{static_cast<int>(link.start.x) - first.i,
                                 static_cast<int>(link.start.y) - first.j};
            const CellIndex to{from.i + static_cast<int>(link.along.x),
                               from.j + static_cast<int>(link.along.y)};
            for (int j = std::max(std::min(from.j, to.j) - 1, 0);
                 j <= std::min(std::max(from.j, to.j) + 1, water.ny() - 1); ++j) {
                for (int i = std::max(std::min(from.i, to.i) - 1, 0);
                     i <= std::min(std::max(from.i, to.i) + 1, water.nx() - 1); ++i) {
                    const Nearest nearest = nearest_on(link.along, link.per_length_squared,
                                                       i - from.i, j - from.j);
                    if (nearest.distance_squared <= reach * reach) {
                        visit(water.index(i, j), k);
                    }
                }
            }
        }
    };
    near_ = NearLists(water.size(), for_reached);
}

double FlowLinks::rounding(double u, double v) const {
    if (streams_.empty()) {
        return round_most;
    }
    const int column = std::clamp(nearest_cell(u) - first_.i, 0, diagonals_.nx() - 1);
    const int row = std::clamp(nearest_cell(v) - first_.j, 0, diagonals_.ny() - 1);
    double least = 1.0;  // c
    for (const std::uint32_t k : near_.of(diagonals_.index(column, row))) {
        const Stream& link = streams_[k];
        const Nearest nearest =
            nearest_on(link.along, link.per_length_squared, u - link.start.x, v - link.start.y);
        const double on_link = 1.0 - (link.stream + nearest.t * link.stream_change);
        const double room = (least - on_link) * stream_reach;  // further away it is not the least
        if (room > 0.0 && nearest.distance_squared < room * room) {
            least = std::sqrt(nearest.distance_squared) / stream_reach + on_link;
        }
    }
    return std::max(round_most * smooth_step(least), round_least);
}

}  // namespace lm
