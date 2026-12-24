#include "core/river_shape.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lm {

double river_width_m(double discharge_m3_s) {
    if (!(std::isfinite(discharge_m3_s) && discharge_m3_s >= 0.0)) {
        throw std::invalid_argument("river_width_m: the discharge must be finite and >= 0");
    }
    return river_width_coefficient_m * std::pow(discharge_m3_s, river_width_exponent);
}

double channel_depth_m(double discharge_m3_s) {
    return std::min(channel_depth_coefficient_m * std::pow(discharge_m3_s, channel_depth_exponent),
                    channel_most_depth_m);
}

}  // namespace lm
