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
    LegendRange heights_m = {};  // the lowest and the highest ground
    // Whether the heights' colours start there: in 3D, and where 2D shows water.
    bool from_sea_level = false;
    LegendRange areas_m2 = {};  // one cell and the largest drainage area
    double uplift_m_per_yr = 0.0;
};

struct Legend {
    // Two colours in place of a bar: the first label is of area_ramp's last colour, the second
    // of its first.
    bool two_kinds = false;
    bool height = false;              // the bar is height_ramp
    bool two_sided = false;           // uplift_ramp, and area_ramp if it is neither
    std::vector<std::string> labels;  // evenly spaced from left to right
};

Legend legend_of(GroundColour colour, const LegendInput& input);

}  // namespace lm
