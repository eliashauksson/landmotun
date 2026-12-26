#pragma once

// What the app's legend says about the ground's colour (GroundColour, core/colour_scales.hpp):
// the values at places of its colour bar.

#include <string>
#include <vector>

#include "core/colour_scales.hpp"

namespace lm {

struct LegendRange {
    double low = 0.0;
    double high = 0.0;
};

// Of the map and the world shown.
struct LegendInput {
    // Where the heights' colours start: in 3D, and where 2D shows water, at the lowest level
    // that the sea reaches (lowest_sea_level), else at the lowest ground.
    double colours_from_m = 0.0;
    double highest_m = 0.0;  // the highest ground
    LegendRange areas_m2 = {};  // one cell and the largest drainage area
    double uplift_m_per_yr = 0.0;
};

struct Legend {
    // Two colours in place of a bar of scale_of the ground's colour (core/colour_scales.hpp):
    // the first label is of area_ramp's last colour, the second of its first.
    bool two_kinds = false;
    std::vector<std::string> labels;  // evenly spaced from left to right
};

Legend legend_of(GroundColour colour, const LegendInput& input);

}  // namespace lm
