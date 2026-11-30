#include "sim/hillshade.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace lm {

Field2D<double> hillshade(const Field2D<double>& z, double sun_azimuth_deg,
                          double sun_altitude_deg) {
    if (z.empty()) {
        throw std::invalid_argument("hillshade: field is empty");
    }
    if (!(std::isfinite(sun_azimuth_deg) && std::isfinite(sun_altitude_deg))) {
        throw std::invalid_argument("hillshade: sun angles must be finite");
    }

    constexpr double radians = std::numbers::pi / 180.0;
    const double azimuth = sun_azimuth_deg * radians;
    const double altitude = sun_altitude_deg * radians;
    const double sun_east = std::sin(azimuth) * std::cos(altitude);
    const double sun_north = std::cos(azimuth) * std::cos(altitude);
    const double sun_up = std::sin(altitude);

    Field2D<double> shade(z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y());
    const double scale = 1.0 / (8.0 * z.dx());
    for (int j = 0; j < z.ny(); ++j) {
        const int south = std::max(j - 1, 0);
        const int north = std::min(j + 1, z.ny() - 1);
        for (int i = 0; i < z.nx(); ++i) {
            const int west = std::max(i - 1, 0);
            const int east = std::min(i + 1, z.nx() - 1);

            const double p = scale * ((z(east, north) + 2.0 * z(east, j) + z(east, south)) -
                                      (z(west, north) + 2.0 * z(west, j) + z(west, south)));
            const double q = scale * ((z(west, north) + 2.0 * z(i, north) + z(east, north)) -
                                      (z(west, south) + 2.0 * z(i, south) + z(east, south)));

            const double dot = (-p * sun_east - q * sun_north + sun_up) /
                               std::sqrt(p * p + q * q + 1.0);
            shade(i, j) = std::clamp(dot, 0.0, 1.0);
        }
    }
    return shade;
}

}  // namespace lm
