#pragma once

// What hillslope processes (creep in sim/diffusion.cpp, debris in
// sim/landslides.cpp) do with material that reaches a base-level or lake cell.

#include <cstddef>

#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/lakes.hpp"

namespace lm::detail {

// Gives v (m) at the fixed cell c to its lake group if it is a lake cell, and
// returns true. Else returns false, so that the caller counts v as out, and at a
// mouth cell adds it to the mouths. lakes and mouths may be null.
inline bool give_to_fixed_cell(const DepressionFill& fill, std::size_t c, double v,
                               LakeGroups* lakes, RiverMouths* mouths) {
    if (lakes && !lakes->empty() && lakes->is_lake(c)) {
        lakes->creep[static_cast<std::size_t>(lakes->slot[c])].add(v);
        return true;
    }
    if (mouths && fill.sea.values()[c] != 0) {
        mouths->add(c, v);
    }
    return false;
}

}  // namespace lm::detail
