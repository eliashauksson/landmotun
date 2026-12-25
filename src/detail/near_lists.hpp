#pragma once

// What the river channels and the base's flow links share: both look at each point for the
// nearest of the lines listed under the point's cell.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/math.hpp"

namespace lm {

// Where a line is nearest to a point that is at (x, y) from its start: the part of the way along
// it, 0 to 1, the way from there to the point, and the square of its length.
struct Nearest {
    double t;
    vec2 off;
    double distance_squared;
};
inline Nearest nearest_on(vec2 along, double per_length_squared, double x, double y) {
    const double t = std::clamp((x * along.x + y * along.y) * per_length_squared, 0.0, 1.0);
    const vec2 off{x - t * along.x, y - t * along.y};
    return {.t = t, .off = off, .distance_squared = off.x * off.x + off.y * off.y};
}

// For each cell of a box the numbers of the items that can reach a point nearest to it, in
// ascending order: so the sums of a point are the same from every box.
class NearLists {
public:
    NearLists() = default;  // no cells: `of` may not be called
    // for_reached(visit) calls visit(n, k) for every cell n that item k can reach, the items in
    // ascending order.
    template <typename ForReached>
    NearLists(std::size_t cells, ForReached for_reached) : start_(cells + 1) {
        struct Reached {
            std::size_t cell;
            std::uint32_t item;
        };
        std::vector<Reached> reached;
        for_reached([&](std::size_t n, std::size_t k) {
            ++start_[n + 1];
            reached.push_back({n, static_cast<std::uint32_t>(k)});
        });
        for (std::size_t n = 1; n < start_.size(); ++n) {
            start_[n] += start_[n - 1];
        }
        items_.resize(reached.size());
        std::vector<std::uint32_t> next(start_.begin(), start_.end() - 1);
        for (const auto& [cell, item] : reached) {
            items_[next[cell]++] = item;
        }
    }

    std::span<const std::uint32_t> of(std::size_t n) const {
        return std::span(items_).subspan(start_[n], start_[n + 1] - start_[n]);
    }

private:
    // Cell n's are items_[k] for k from start_[n] up to, not including, start_[n + 1].
    std::vector<std::uint32_t> start_;
    std::vector<std::uint32_t> items_;
};

}  // namespace lm
