#include "detail/flow_base.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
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

// Where a link is nearest to a point that is at (x, y) from its start: the part of the way along
// it, 0 to 1, and the square of the distance.
struct Nearest {
    double t;
    double distance_squared;
};
Nearest nearest_on(vec2 along, double per_length_squared, double x, double y) {
    const double t = std::clamp((x * along.x + y * along.y) * per_length_squared, 0.0, 1.0);
    const double off_x = x - t * along.x;
    const double off_y = y - t * along.y;
    return {.t = t, .distance_squared = off_x * off_x + off_y * off_y};
}

}  // namespace

FlowLinks::FlowLinks(const DetailSource& source, const Field2D<double>& water, CellIndex first)
    : first_(first), width_(water.nx()), height_(water.ny()) {
    if (source.receiver == nullptr) {
        return;
    }
    const Field2D<double>& ground = *source.ground;
    const double cell_m2 = ground.dx() * ground.dx();
    diagonals_.resize(water.size());
    std::vector<double> streams(water.size());  // of every cell
    for (int j = 0; j < height_; ++j) {
        for (int i = 0; i < width_; ++i) {
            if (water(i, j) == 0.0) {
                streams[water.index(i, j)] =
                    stream_share(source.area_m2->values()[ground.index(first.i + i, first.j + j)]);
            }
        }
    }
    // The cells that start the links of streams_, in the same order.
    std::vector<CellIndex> starts;
    for (int j = 0; j < height_; ++j) {
        for (int i = 0; i < width_; ++i) {
            const std::size_t k = ground.index(first.i + i, first.j + j);
            const CellIndex receiver = cell_of(source, source.receiver->values()[k]);
            const CellIndex to{receiver.i - first.i, receiver.j - first.j};
            const CellIndex along{to.i - i, to.j - j};
            if (water(i, j) != 0.0 || along == CellIndex{0, 0} || !water.in_bounds(to.i, to.j)) {
                continue;
            }
            if (along.i != 0 && along.j != 0) {
                Diagonals& square = diagonals_[water.index(std::min(i, to.i), std::min(j, to.j))];
                double& most = along.i == along.j ? square.slash : square.back;
                most = std::max(most, flow_say(source.area_m2->values()[k], cell_m2));
            }
            const double stream = streams[water.index(i, j)];
            const double next =
                water(to.i, to.j) != 0.0 ? stream : streams[water.index(to.i, to.j)];
            if (stream > 0.0 || next > 0.0) {
                const vec2 step{static_cast<double>(along.i), static_cast<double>(along.j)};
                streams_.push_back({.start = {static_cast<double>(first.i + i),
                                              static_cast<double>(first.j + j)},
                                    .along = step,
                                    .per_length_squared =
                                        1.0 / (step.x * step.x + step.y * step.y),
                                    .stream = stream,
                                    .stream_change = next - stream});
                starts.push_back({i, j});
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
            const CellIndex from = starts[k];
            const CellIndex to{from.i + static_cast<int>(link.along.x),
                               from.j + static_cast<int>(link.along.y)};
            for (int j = std::max(std::min(from.j, to.j) - 1, 0);
                 j <= std::min(std::max(from.j, to.j) + 1, height_ - 1); ++j) {
                for (int i = std::max(std::min(from.i, to.i) - 1, 0);
                     i <= std::min(std::max(from.i, to.i) + 1, width_ - 1); ++i) {
                    const Nearest nearest = nearest_on(link.along, link.per_length_squared,
                                                       i - from.i, j - from.j);
                    if (nearest.distance_squared <= reach * reach) {
                        visit(water.index(i, j), k);
                    }
                }
            }
        }
    };
    near_start_.assign(water.size() + 1, 0);
    for_reached([&](std::size_t n, std::size_t) { ++near_start_[n + 1]; });
    for (std::size_t n = 1; n < near_start_.size(); ++n) {
        near_start_[n] += near_start_[n - 1];
    }
    near_.resize(near_start_.back());
    std::vector<std::uint32_t> next(near_start_.begin(), near_start_.end() - 1);
    for_reached([&](std::size_t n, std::size_t k) {
        near_[next[n]++] = static_cast<std::uint32_t>(k);
    });
}

double FlowLinks::rounding(double u, double v) const {
    if (streams_.empty()) {
        return round_most;
    }
    const int column = std::clamp(nearest_cell(u) - first_.i, 0, width_ - 1);
    const int row = std::clamp(nearest_cell(v) - first_.j, 0, height_ - 1);
    const std::size_t n = static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) +
                          static_cast<std::size_t>(column);
    double least = 1.0;  // c
    for (std::uint32_t k = near_start_[n]; k < near_start_[n + 1]; ++k) {
        const Stream& link = streams_[near_[k]];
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
