#include "session/legend.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

#include "core/number_text.hpp"
#include "core/sea_level.hpp"

namespace lm {

namespace {

constexpr int sediment_labels = 5;

std::string whole_metres(double height_m) {
    return grouped_text(std::round(height_m) + 0.0) + " m";  // + 0.0: no "-0 m"
}

// Three digits: a rate can be typed with many, and the values must fit side by side.
std::string rate(double mm_per_yr) {
    return number_text(std::strtod(std::format("{:.3g}", mm_per_yr).c_str(), nullptr));
}

std::string km2(double area_m2) { return grouped_text(two_digits(area_m2 / 1e6)); }

std::string thickness(double metres) {
    return metres < 1.0 ? number_text(two_digits(100.0 * metres)) + " cm"
                        : number_text(two_digits(metres)) + " m";
}

// Its scale is logarithmic, so even steps along the bar are equal factors.
std::vector<std::string> thicknesses() {
    std::vector<std::string> labels;
    for (int k = 0; k < sediment_labels; ++k) {
        const double at = static_cast<double>(k) / (sediment_labels - 1);
        labels.push_back(thickness(
            sediment_scale_low_m * std::pow(sediment_scale_high_m / sediment_scale_low_m, at)));
    }
    return labels;
}

}  // namespace

Legend legend_of(GroundColour colour, const LegendInput& input) {
    switch (colour) {
        case GroundColour::natural: {
            const double low = input.from_sea_level ? sea_level_m : input.heights_m.low;
            // Not below it on a map that lies under the sea.
            return {.height = true,
                    .labels = {whole_metres(low), whole_metres(std::max(input.heights_m.high, low))}};
        }
        case GroundColour::area: {
            // Logarithmic as well: the middle is the geometric mean.
            const double middle = std::sqrt(input.areas_m2.low * input.areas_m2.high);
            return {.labels = {km2(input.areas_m2.low), km2(middle),
                               km2(input.areas_m2.high) + " km²"}};
        }
        case GroundColour::uplift: {
            const double mm_per_yr = 1000.0 * input.uplift_m_per_yr;
            // 0 less the rate and not its negative: no "-0" where there is no uplift.
            return {.two_sided = true,
                    .labels = {rate(0.0 - mm_per_yr), "0", rate(mm_per_yr) + " mm/yr"}};
        }
        case GroundColour::sediment: return {.labels = thicknesses()};
        case GroundColour::hardness: return {.two_kinds = true, .labels = {"hard", "soft"}};
    }
    return {};
}

}  // namespace lm
