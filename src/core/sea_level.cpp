#include "core/sea_level.hpp"

#include <cmath>
#include <stdexcept>

#include "core/units.hpp"

namespace lm {

double sea_level_at(const SeaCurve& curve, double time_s) {
    if (!curve.moves()) {
        return 0.0;
    }
    const double years = time_s / seconds_per_year;
    const double back_at_0_yr = curve.fall_yr + curve.rise_yr;
    const double t = std::fmod(years, back_at_0_yr + curve.high_yr);
    if (t <= curve.fall_yr) {
        return 0.0 - curve.fall_m * (t / curve.fall_yr);
    }
    if (t < back_at_0_yr) {
        return 0.0 - curve.fall_m * ((back_at_0_yr - t) / curve.rise_yr);
    }
    return 0.0;
}

void check_sea_curve(const SeaCurve& curve) {
    for (const double value : {curve.fall_m, curve.fall_yr, curve.rise_yr, curve.high_yr}) {
        if (!(std::isfinite(value) && value >= 0.0)) {
            throw std::invalid_argument(
                "sea: the fall and the three lengths must be finite and at least 0");
        }
    }
    if (curve.moves() && !(curve.fall_yr > 0.0 && curve.rise_yr > 0.0)) {
        throw std::invalid_argument(
            "sea: a sea that moves needs a fall and a rise of more than 0 years");
    }
}

}  // namespace lm
