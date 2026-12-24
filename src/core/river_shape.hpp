#pragma once

// How wide and how deep a river is, from its mean discharge. The 3D view (core/view3d.hpp),
// the channels of the finer ground (detail/ground.hpp) and the valley floors (sim/floors.hpp)
// share these two laws.
//
// WIDTH LAW. A river's width follows its mean discharge Q, m^3/s:
//   width = river_width_coefficient_m * Q^river_width_exponent, metres
// (Moody & Troutman 2002), so 1.2 m at 0.03 m^3/s, 12 m at 3 and 228 m at 1000.
// Q is the drainage area times the rain, the simulation's own discharge
// (sim/drainage.hpp). The exponent is Leopold & Maddock's (1953) too; the coefficient
// was read only as other papers quote it. Real rivers scatter by about a factor of 2
// around the law, and below about 1 m^3/s, where most of our rivers are, no source that
// was read fits it. It is the width of the water at mean flow, not of the channel
// (docs/research/s46e-river-width.md).
// shaders/terrain.frag repeats it, with the constants as uniforms, and
// tools/python/landform_valleys.py and step_floors.py have copies.
//
// DEPTH LAW. A river's mean depth over its width follows Q too:
//   depth = min(channel_depth_coefficient_m * Q^channel_depth_exponent, channel_most_depth_m)
// in metres (Moody & Troutman 2002, as docs/research/s46e-river-width.md quotes it; Leopold &
// Maddock 1953 give an exponent of 0.4). tools/python/step_floors.py has a copy.

namespace lm {

inline constexpr double river_width_coefficient_m = 7.2;
inline constexpr double river_width_exponent = 0.5;
inline constexpr double channel_depth_coefficient_m = 0.27;
inline constexpr double channel_depth_exponent = 0.39;
inline constexpr double channel_most_depth_m = 10.0;  // the law's at about 10 000 m^3/s

// WIDTH LAW, metres. Throws std::invalid_argument unless the discharge is finite and not
// negative.
double river_width_m(double discharge_m3_s);

// DEPTH LAW, metres, for a discharge that is not negative.
double channel_depth_m(double discharge_m3_s);

}  // namespace lm
