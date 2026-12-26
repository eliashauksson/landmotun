#pragma once

// Internal to lm_sim: the neighbour scan and the flood that depression filling
// and flow routing share. Cells are indices k = j * nx + i, kept in 32 bits.
//
// FLOODS. How the FILLED SURFACE (sim/depressions.hpp) and the ROUTING SURFACE
// (sim/flow.hpp) are found. Both are fixed by their definitions, whatever the
// order cells are taken in, so only cells whose neighbours need an order wait in
// a queue. With z the ground and v the surface being made, each cell set once:
//   Take the lowest cell c from the queue; call its v L. SPREAD from c: every
//   neighbour n that is not set gets v = z if z[n] > L, and is grown from. Else
//   it gets L (the fill), and is spread from in the same way, also at L; or
//   L + routing_epsilon_m (the routing surface), and is queued.
//   GROW from a cell g: every neighbour m that is not set and has z[m] > v[g]
//   gets v = z, and is grown from in turn.
//   When there is nothing left to grow from, queue each grown cell that still has
//   a neighbour that is not set.
// Why a grown value is right: neither surface is ever below the ground, and a
// cell whose ground is above a neighbour's v needs nothing more. Why one set from
// L is right: no neighbour of n has a v below L. One that is set would have been
// taken from the queue before c and have set n: a cell grown in an earlier round
// was queued at its end, as n was not set, and all grown in this round are above
// L. One that is not set would lead, down its own way to base level, to a set
// cell below L beside a cell that is not set, which would also have been taken
// before c.
// Everything queued is above L, as FloodQueue needs.

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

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

// Seeds a flood (FLOODS above). Every base-level cell is done from the start, its level
// sea_m on sea and its ground elsewhere. Only those with something to
// spread to go into the queue: the whole sea away from its shore stays out,
// which keeps the queue small when much of the map is sea. Returns whether
// there is a base-level cell.
inline bool seed_flood(int nx, int ny, std::span<const double> height,
                       std::span<const std::uint8_t> sea, std::span<const std::uint8_t> base,
                       double sea_m, std::span<double> level, std::span<std::uint8_t> done,
                       FloodQueue& queue) {
    bool any_base = false;
    const auto count = static_cast<std::uint32_t>(base.size());
    for (std::uint32_t k = 0; k < count; ++k) {
        if (base[k] == 0) {
            continue;
        }
        any_base = true;
        done[k] = 1;
        level[k] = sea[k] != 0 ? sea_m : height[k];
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

// FLOODS above: sets level on every cell that is joined to base level, with the sea at
// sea_m. lift(L) is the level of a neighbour whose ground is not above L: L itself, and
// the cell is spread from at once, or more, and it is queued. Returns whether there is a
// base-level cell.
template <typename Lift>
bool flood(int nx, int ny, std::span<const double> height, std::span<const std::uint8_t> sea,
           std::span<const std::uint8_t> base, double sea_m, std::span<double> level,
           Lift lift) {
    std::vector<std::uint8_t> done(height.size(), 0);  // 1 once a cell's level is set
    FloodQueue queue;
    if (!seed_flood(nx, ny, height, sea, base, sea_m, level, done, queue)) {
        return false;
    }
    // Lists and not recursion, which would overflow the call stack on a long slope.
    std::vector<std::uint32_t> level_cells;  // to spread from, at the level taken
    std::vector<std::uint32_t> grown;        // to grow from, all above it
    std::vector<std::uint32_t> waiting;      // grown from, with a neighbour then not set

    // Sets every neighbour of k that is above `from`, and calls lower(n) for each
    // other one that is not set.
    const auto set_higher = [&](std::uint32_t k, double from, auto lower) {
        for_neighbours(k, nx, ny, [&](std::uint32_t n) {
            if (done[n] != 0) {
                return;
            }
            if (height[n] > from) {
                done[n] = 1;
                level[n] = height[n];
                grown.push_back(n);
            } else {
                lower(n);
            }
        });
    };
    const auto spread = [&](std::uint32_t k, double taken) {
        set_higher(k, taken, [&](std::uint32_t n) {
            done[n] = 1;
            level[n] = lift(taken);
            if (level[n] > taken) {
                queue.push(level[n], n);
            } else {
                level_cells.push_back(n);
            }
        });
    };
    const auto grow = [&](std::uint32_t k) {
        bool neighbour_left = false;
        set_higher(k, level[k], [&](std::uint32_t) { neighbour_left = true; });
        if (neighbour_left) {
            waiting.push_back(k);
        }
    };
    const auto take_last = [](std::vector<std::uint32_t>& cells) {
        const std::uint32_t k = cells.back();
        cells.pop_back();
        return k;
    };

    while (!queue.empty()) {
        const Queued lowest = queue.pop();
        spread(lowest.index, lowest.level);
        while (!level_cells.empty()) {
            spread(take_last(level_cells), lowest.level);
        }
        while (!grown.empty()) {
            grow(take_last(grown));
        }
        for (const std::uint32_t k : waiting) {
            bool neighbour_left = false;
            for_neighbours(k, nx, ny, [&](std::uint32_t n) {
                neighbour_left = neighbour_left || done[n] == 0;
            });
            if (neighbour_left) {
                queue.push(level[k], k);
            }
        }
        waiting.clear();
    }
    return true;
}

}  // namespace lm::detail
