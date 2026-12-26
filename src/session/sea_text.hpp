#pragma once

// What the app's bar says about a sea that moves.

#include <string>

#include "core/sea_level.hpp"
#include "session/map_data.hpp"

namespace lm {

// Levels and years in whole numbers.
struct SeaText {
    std::string level;  // "sea -60 m"
    std::string part;   // "falling, 40,000 yr left"

    bool operator==(const SeaText&) const = default;
};

// Of the map shown: the level of its water, and the part of the cycle at its world's time. The
// world's sea must move.
SeaText sea_text(const MapData& map);

// Texts at least as long as any that sea_text gives while the sea follows this curve: the lowest
// level, and the longest of the three lengths.
SeaText widest_sea_text(const SeaCurve& curve);

}  // namespace lm
