#pragma once

namespace lm {

// The height that the sea stands at when it does not move, and the highest that it
// reaches when it does: metres. Heights are counted from it. Only the starting ground is
// made with it (sim/uplift.cpp). A step, and all that asks which cells are sea, takes the
// level of the moment, sea_level_at, and all that draws takes the one that the map's water was
// found with, DepressionFill::sea_level_m.
inline constexpr double sea_level_m = 0.0;

// The curve of the sea, [sea] of a config and part of a world (sim/world.hpp).
//
// THE CURVE. The sea falls, rises again, stays high for a while, and starts over. Its
// level at a time, in metres, with the operations in this order (IEEE double
// arithmetic, no fused multiply-add):
//   years = time_s / seconds_per_year
//   t     = fmod(years, fall_yr + rise_yr + high_yr)
//   level = 0.0 - fall_m * (t / fall_yr)                        if t <= fall_yr
//           0.0 - fall_m * ((fall_yr + rise_yr - t) / rise_yr)  else if t < fall_yr + rise_yr
//           0.0                                                 else
// fall_yr + rise_yr is added first wherever it occurs. 0.0 - x gives 0 and not -0 at the
// start. A fall of 0 is a fixed sea at 0, whatever the other three are. The level is
// never above 0. It follows from the time alone, so neither the level nor the place in
// the cycle is saved.
// The second version is sea_level_at in tools/python/lmio.py.
struct SeaCurve {
    double fall_m = 0.0;   // how far it falls, m, >= 0; 0: the sea stays at 0
    double fall_yr = 0.0;  // the length of the fall, > 0 if the sea moves
    double rise_yr = 0.0;  // of the rise, > 0 if the sea moves
    double high_yr = 0.0;  // how long it then stays at 0, >= 0

    bool moves() const { return fall_m > 0.0; }

    bool operator==(const SeaCurve&) const = default;
};

// THE CURVE, metres. The curve must pass check_sea_curve, and time_s must not be
// negative if it moves.
double sea_level_at(const SeaCurve& curve, double time_s);

// The lowest level that the sea reaches, metres: 0.0 - fall_m, so 0 and not -0 for a fixed sea.
double lowest_sea_level(const SeaCurve& curve);

enum class SeaPart { falling, rising, high };
const char* sea_part_name(SeaPart part);  // "falling", "rising", "high"

// What the sea does at a time, and for how many years more. With t of THE CURVE: falling while
// t < fall_yr, rising while t < fall_yr + rise_yr, else high; at a corner the part that begins.
struct SeaMoment {
    SeaPart part;
    double left_yr;
};

// The curve must move and pass check_sea_curve, and time_s must not be negative.
SeaMoment sea_moment_at(const SeaCurve& curve, double time_s);

// Throws std::invalid_argument for a number that is negative or not finite, and, if the
// curve moves, for a fall or a rise of length 0. SeaCurve{} passes.
void check_sea_curve(const SeaCurve& curve);

}  // namespace lm
