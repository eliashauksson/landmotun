#pragma once

// Internal to lm_sim: the neighbour scan and the queue order that depression
// filling and flow routing share. Both results depend on them, so there is one
// definition. Cells are indices k = j * nx + i, kept in 32 bits.

#include <algorithm>
#include <cstdint>

namespace lm::detail {

// A cell waiting in a Priority-Flood queue, with its water surface.
struct Queued {
    double level;
    std::uint32_t index;
};

// For the std:: heap functions, which keep the "largest" element on top: this
// puts the lowest level there, and among equal levels the lowest index. No two
// cells compare equal, so the order cells leave the queue in does not depend on
// the standard library.
struct After {
    bool operator()(const Queued& a, const Queued& b) const {
        return a.level != b.level ? a.level > b.level : a.index > b.index;
    }
};

// Calls visit(index) for each of the up to 8 neighbours of the cell, in
// increasing index order.
template <typename Visit>
void for_neighbours(std::uint32_t index, int nx, int ny, Visit visit) {
    const auto width = static_cast<std::uint32_t>(nx);
    const int i = static_cast<int>(index % width);
    const int j = static_cast<int>(index / width);
    for (int nj = std::max(j - 1, 0); nj <= std::min(j + 1, ny - 1); ++nj) {
        for (int ni = std::max(i - 1, 0); ni <= std::min(i + 1, nx - 1); ++ni) {
            if (ni != i || nj != j) {
                visit(static_cast<std::uint32_t>(nj) * width + static_cast<std::uint32_t>(ni));
            }
        }
    }
}

}  // namespace lm::detail
