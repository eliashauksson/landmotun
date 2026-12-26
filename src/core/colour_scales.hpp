#pragma once

// The colours of the pictures that both views and the previews share: the colour scales and
// what colours the ground. RGB, each in [0, 1]. shaders/map.frag and shaders/terrain.frag
// repeat the three tables and how they are read (tests/test_shader_copies.cpp compares the
// tables, `landmotun --check-shading` the pictures); the renderers pass them the constants.

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <stdexcept>

namespace lm {

using Rgb = std::array<double, 3>;

// Evenly spaced stops from low to high ground.
inline constexpr std::array<Rgb, 6> height_ramp{{
    {0.20, 0.38, 0.24},  // dark green
    {0.45, 0.60, 0.31},  // green
    {0.80, 0.76, 0.47},  // sand
    {0.65, 0.49, 0.31},  // brown
    {0.62, 0.59, 0.57},  // grey
    {0.97, 0.97, 0.97},  // near white
}};

// The scale of the drainage area, the sediment and the rock's hardness: stops of matplotlib's
// viridis, from purple to yellow, which gets steadily lighter, unlike the ramp used for height.
inline constexpr std::array<Rgb, 6> area_ramp{{
    {0.267, 0.005, 0.329},
    {0.254, 0.265, 0.530},
    {0.164, 0.471, 0.558},
    {0.135, 0.659, 0.518},
    {0.478, 0.821, 0.318},
    {0.993, 0.906, 0.144},
}};

// The scale of the uplift map. Sinks, stays, rises: from -1 to 1 times the uplift rate.
inline constexpr std::array<Rgb, 5> uplift_ramp{{
    {0.416, 0.318, 0.639},  // purple
    {0.600, 0.545, 0.760},
    {0.930, 0.920, 0.910},  // light grey
    {0.980, 0.720, 0.390},
    {0.880, 0.510, 0.080},  // orange
}};

// The colour at t on a table of stops: 0 is the first and 1 the last; t is clamped.
inline Rgb colour_on(std::span<const Rgb> stops, double t) {
    const double position = std::clamp(t, 0.0, 1.0) * static_cast<double>(stops.size() - 1);
    const std::size_t below = std::min(static_cast<std::size_t>(position), stops.size() - 2);
    const double f = position - static_cast<double>(below);
    Rgb colour{};
    for (std::size_t c = 0; c < colour.size(); ++c) {
        colour[c] = stops[below][c] + f * (stops[below + 1][c] - stops[below][c]);
    }
    return colour;
}

// What colours the ground, in 2D and in 3D: its height (natural), the logarithm of the
// drainage area, the uplift map, the logarithm of the sediment's thickness or whether the
// rock is hard. The shaders read these as numbers (u_ground), in this order from 0.
enum class GroundColour { natural, area, uplift, sediment, hardness };
inline constexpr std::array ground_colours = {GroundColour::natural, GroundColour::area,
                                              GroundColour::uplift, GroundColour::sediment,
                                              GroundColour::hardness};

// The table of a ground colour's scale.
inline std::span<const Rgb> scale_of(GroundColour ground) {
    switch (ground) {
        case GroundColour::natural: return height_ramp;
        case GroundColour::uplift: return uplift_ramp;
        default: return area_ramp;
    }
}

// The colour of a value from 0 to 1 on the scale of a ground colour other than natural. For
// the uplift map that value is 0.5 + 0.5 * factor.
inline Rgb scale_colour(GroundColour ground, double t) { return colour_on(scale_of(ground), t); }

// The ends of the sediment's scale, metres. Thinner takes the first colour, thicker the last.
inline constexpr double sediment_scale_low_m = 0.01;
inline constexpr double sediment_scale_high_m = 100.0;

// A coloured ground takes this share of the light's shades and the full light for the rest,
// so that the scale stays readable.
inline constexpr double ground_light_share = 0.5;

// THE RIVER'S COLOUR over a coloured ground: over the sediment near white where the scale's
// value is below the cut and dark blue from it on; dark blue all over the uplift map, whose
// scale is light in the middle; and one blue over the rock's hardness, whose two colours it
// is far from. The value decides and not the shaded colour, so a river does not change with
// the hills' shadows.
inline constexpr Rgb river_on_dark_colour = {0.95, 0.97, 1.0};
inline constexpr Rgb river_on_light_colour = {0.04, 0.07, 0.24};
inline constexpr Rgb river_on_rock_colour = {0.16, 0.51, 1.0};
inline constexpr double river_colour_cut = 0.5;

// THE RIVER'S COLOUR where the scale's value is t. Throws std::invalid_argument for the
// natural ground, whose rivers are coloured by their size, and for the drainage area, over
// which none are drawn.
inline Rgb river_over(GroundColour ground, double t) {
    switch (ground) {
        case GroundColour::uplift: return river_on_light_colour;
        case GroundColour::sediment:
            return t < river_colour_cut ? river_on_dark_colour : river_on_light_colour;
        case GroundColour::hardness: return river_on_rock_colour;
        case GroundColour::natural:
        case GroundColour::area: break;
    }
    throw std::invalid_argument("river_over: this ground gives its rivers no colour");
}

}  // namespace lm
