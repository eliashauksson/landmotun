#pragma once

// CPU hillshade for map previews: Lambert shading of the surface under a
// distant sun, with slopes from Horn's 3x3 method (B. K. P. Horn, "Hill
// shading and the reflectance map", Proc. IEEE 69, 1981).
//
// Axes are east (x, i), north (y, j) and up. With p = dz/dx and q = dz/dy,
// the upward surface normal is (-p, -q, 1), normalised. The sun direction for
// azimuth az (clockwise from north) and altitude alt (above the horizon) is
//   (sin az * cos alt, cos az * cos alt, sin alt).
// The shade is max(0, normal . sun), in [0, 1]. Flat ground gives sin(alt).
// There are no cast shadows.
//
// Note: GIS descriptions of Horn's method usually count rows southwards. Here
// j counts northwards.
//
// Horn's slopes, with z(di, dj) the neighbour at offset (di, dj):
//   p = [z(1,1) + 2 z(1,0) + z(1,-1) - z(-1,1) - 2 z(-1,0) - z(-1,-1)] / (8 dx)
//   q = [z(-1,1) + 2 z(0,1) + z(1,1) - z(-1,-1) - 2 z(0,-1) - z(1,-1)] / (8 dx)
//
// A neighbour outside the grid takes the value of the nearest cell inside it.
// This flattens the slope across the outermost cells (a plane's slope is
// halved there).

#include "core/field2d.hpp"

namespace lm {

inline constexpr double hillshade_default_azimuth_deg = 315.0;  // from the north-west
inline constexpr double hillshade_default_altitude_deg = 45.0;

// Unit vector pointing towards the sun, from the formula above.
struct SunDirection {
    double east = 0.0;
    double north = 0.0;
    double up = 0.0;
};

SunDirection sun_direction(double azimuth_deg, double altitude_deg);

// z in metres; its dx() gives the real cell size. Throws std::invalid_argument
// if z is empty or an angle is not finite.
Field2D<double> hillshade(const Field2D<double>& z,
                          double sun_azimuth_deg = hillshade_default_azimuth_deg,
                          double sun_altitude_deg = hillshade_default_altitude_deg);

}  // namespace lm
