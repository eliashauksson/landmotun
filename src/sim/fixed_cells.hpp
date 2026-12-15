#pragma once

// What hillslope processes (creep in sim/diffusion.cpp, debris in
// sim/landslides.cpp) do with material that reaches a cell they cannot change: a
// base-level, lake or river cell.

#include <cstddef>

#include "sim/channels.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/lakes.hpp"

namespace lm::detail {

// Where that material went.
enum class GivenTo {
    lake,   // its group's creep
    river,  // handed over (THE HAND-OVER, sim/channels.hpp)
    out,    // off the land: the caller counts it as out
};

// Gives v (m) at the fixed cell c to its lake group if it is a lake cell, and to the
// river if it is a river cell. Else it is out, and at a mouth cell also added to the
// mouths. lakes, mouths and hand_over may be null.
inline GivenTo give_to_fixed_cell(const DepressionFill& fill, std::size_t c, double v,
                                  LakeGroups* lakes, RiverMouths* mouths,
                                  HandOver* hand_over) {
    if (hand_over && hand_over->is_river(c)) {
        hand_over->add(c, v);
        return GivenTo::river;
    }
    if (lakes && !lakes->empty() && lakes->is_lake(c)) {
        lakes->creep[static_cast<std::size_t>(lakes->slot[c])].add(v);
        return GivenTo::lake;
    }
    if (mouths && fill.sea.values()[c] != 0) {
        mouths->add(c, v);
    }
    return GivenTo::out;
}

}  // namespace lm::detail
