#pragma once

// Internal to lm_sim: the neighbour scan and the queue that depression
// filling and flow routing share. Both results depend on them, so there is one
// definition. Cells are indices k = j * nx + i, kept in 32 bits.

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include "core/sea_level.hpp"

namespace lm::detail {

// A cell waiting in a Priority-Flood queue, with its water surface.
struct Queued {
    double level;
    std::uint32_t index;
};

// The queue of both floods. It gives out the lowest level first, and among
// equal levels the lowest index. No two cells compare equal, so the order cells
// leave it in is fixed.
//
// A radix heap (Ahuja et al. 1990): cells are kept in buckets by the highest
// bit in which their level differs from the level last taken. Only for floods
// that, once a cell has been taken, push only levels above its level, which
// both do; push throws std::logic_error otherwise. That is also why the cells
// of one level can be sorted once, when the queue reaches it.
class FloodQueue {
public:
    bool empty() const { return size_ == 0; }

    void push(double level, std::uint32_t index) {
        const std::uint64_t key = key_of(level);
        if (key <= last_) {
            throw std::logic_error("FloodQueue: a level not above the level last taken");
        }
        buckets_[static_cast<std::size_t>(std::bit_width(key ^ last_))].push_back({level, index});
        ++size_;
    }

    // The next cell. Not on an empty queue.
    Queued pop() {
        if (buckets_[0].empty()) {
            advance_level();
        }
        const Queued lowest = buckets_[0].back();
        buckets_[0].pop_back();
        --size_;
        return lowest;
    }

private:
    // A whole number that orders as the level does. + 0.0 turns -0 into 0,
    // which compare equal.
    static std::uint64_t key_of(double level) {
        const auto bits = std::bit_cast<std::uint64_t>(level + 0.0);
        constexpr std::uint64_t sign = std::uint64_t{1} << 63;
        return (bits & sign) != 0 ? ~bits : bits | sign;
    }

    // Moves the cells of the lowest level into the first bucket, the lowest
    // index last.
    void advance_level() {
        std::size_t b = 1;
        while (buckets_[b].empty()) {
            ++b;
        }
        std::uint64_t lowest = key_of(buckets_[b].front().level);
        for (const Queued& cell : buckets_[b]) {
            lowest = std::min(lowest, key_of(cell.level));
        }
        last_ = lowest;
        // Each lands in a bucket below b.
        for (const Queued& cell : buckets_[b]) {
            buckets_[static_cast<std::size_t>(std::bit_width(key_of(cell.level) ^ last_))]
                .push_back(cell);
        }
        buckets_[b].clear();
        std::sort(buckets_[0].begin(), buckets_[0].end(),
                  [](const Queued& x, const Queued& y) { return x.index > y.index; });
    }

    std::array<std::vector<Queued>, 65> buckets_;
    std::uint64_t last_ = 0;  // the key of the level last taken
    std::size_t size_ = 0;
};

// Calls visit(index) for each of the up to 8 neighbours of the cell, in
// increasing index order.
template <typename Visit>
void for_neighbours(std::uint32_t index, int nx, int ny, Visit visit) {
    const auto width = static_cast<std::uint32_t>(nx);
    const int i = static_cast<int>(index % width);
    const int j = static_cast<int>(index / width);
    // Nearly every cell: no tests against the edges.
    if (i > 0 && i < nx - 1 && j > 0 && j < ny - 1) {
        visit(index - width - 1);
        visit(index - width);
        visit(index - width + 1);
        visit(index - 1);
        visit(index + 1);
        visit(index + width - 1);
        visit(index + width);
        visit(index + width + 1);
        return;
    }
    for (int nj = std::max(j - 1, 0); nj <= std::min(j + 1, ny - 1); ++nj) {
        for (int ni = std::max(i - 1, 0); ni <= std::min(i + 1, nx - 1); ++ni) {
            if (ni != i || nj != j) {
                visit(static_cast<std::uint32_t>(nj) * width + static_cast<std::uint32_t>(ni));
            }
        }
    }
}

// Seeds a flood. Every base-level cell is done from the start, its level
// sea_level_m on sea and its ground elsewhere. Only those with something to
// spread to go into the queue: the whole sea away from its shore stays out,
// which keeps the queue small when much of the map is sea. Returns whether
// there is a base-level cell.
inline bool seed_flood(int nx, int ny, std::span<const double> height,
                       std::span<const std::uint8_t> sea, std::span<const std::uint8_t> base,
                       std::span<double> level, std::span<std::uint8_t> done, FloodQueue& queue) {
    bool any_base = false;
    const auto count = static_cast<std::uint32_t>(base.size());
    for (std::uint32_t k = 0; k < count; ++k) {
        if (base[k] == 0) {
            continue;
        }
        any_base = true;
        done[k] = 1;
        level[k] = sea[k] != 0 ? sea_level_m : height[k];
        bool shore = sea[k] == 0;
        if (!shore) {
            for_neighbours(k, nx, ny, [&](std::uint32_t n) { shore = shore || sea[n] == 0; });
        }
        if (shore) {
            queue.push(level[k], k);
        }
    }
    return any_base;
}

}  // namespace lm::detail
