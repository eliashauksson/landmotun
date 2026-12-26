#pragma once

// The plane that is seen in flight: a small high-wing plane of flat triangles, and how they are
// placed, lit and hazed. All of that is worked out here for each corner, so that its shader
// (shaders/plane.frag) only passes colours on and repeats no rule. Drawn by
// render/plane_view.hpp.

#include <array>
#include <vector>

#include "core/colour_scales.hpp"
#include "core/flight.hpp"
#include "core/math.hpp"
#include "core/view3d.hpp"

namespace lm {

// In THE PLANE'S AXES: x to the right wing's tip, y to the nose, z up, in metres. The place of
// the flight is at 0.
struct PlaneTriangle {
    std::array<vec3, 3> corners;  // counter-clockwise seen from outside
    Rgb colour;
};

// Closed parts: body, wing, tail, fin and cabin. The left side mirrors the right one.
const std::vector<PlaneTriangle>& plane_shape();

// The colour of a surface that faces normal, with sun the direction to the sun, both unit
// vectors: lit as the ground is, and hazed by haze, 0 to 1 (haze_amount).
Rgb plane_colour(const Rgb& colour, vec3 normal, vec3 sun, double haze);

struct PlaneVertex {
    std::array<float, 3> from_eye;  // metres in the drawn scene, along the world's axes
    std::array<float, 3> colour;
};

// The corners of plane_shape's triangles, three each, for the plane as drawn: its nose along
// line_of_flight and rolled about that by its bank. It keeps its proportions whatever the
// exaggeration. sea_m is the level of the map's sea (core/view3d.hpp), for the haze.
std::vector<PlaneVertex> plane_vertices(const Flight& flight, double exaggeration,
                                        const EyeView& eye, vec3 sun, double sea_m);

}  // namespace lm
