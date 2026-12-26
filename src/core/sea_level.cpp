#include "core/sea_level.hpp"

#include <cmath>
#include <stdexcept>

#include "core/units.hpp"

namespace lm {

namespace {

double back_at_0_yr(const SeaCurve& curve) { return curve.fall_yr + curve.rise_yr; }

double cycle_yr(const SeaCurve& curve) { return back_at_0_yr(curve) + curve.high_yr; }

// t of THE CURVE.
double years_into_cycle(const SeaCurve& curve, double time_s) {
    return std::fmod(time_s / seconds_per_year, cycle_yr(curve));
}

}  // namespace

double sea_level_at(const SeaCurve& curve, double time_s) {
    if (!curve.moves()) {
        return 0.0;
    }
    const double t = years_into_cycle(curve, time_s);
    if (t <= curve.fall_yr) {
        return 0.0 - curve.fall_m * (t / curve.fall_yr);
    }
    if (t < back_at_0_yr(curve)) {
        return 0.0 - curve.fall_m * ((back_at_0_yr(curve) - t) / curve.rise_yr);
    }
    return 0.0;
}

double lowest_sea_level(const SeaCurve& curve) { return 0.0 - curve.fall_m; }

const char* sea_part_name(SeaPart part) {
    switch (part) {
        case SeaPart::falling: return "falling";
        case SeaPart::rising: return "rising";
        case SeaPart::high: return "high";
    }
    return "";
}

SeaMoment sea_moment_at(const SeaCurve& curve, double time_s) {
    const double t = years_into_cycle(curve, time_s);
    if (t < curve.fall_yr) {
        return {SeaPart::falling, curve.fall_yr - t};
    }
    if (t < back_at_0_yr(curve)) {
        return {SeaPart::rising, back_at_0_yr(curve) - t};
    }
    return {SeaPart::high, cycle_yr(curve) - t};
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
