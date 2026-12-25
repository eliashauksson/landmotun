#pragma once

// The picture on the app's New map page: a new map's land before any erosion.

#include <array>
#include <cstdint>
#include <vector>

#include "core/config.hpp"

namespace lm {

struct MapPreview {
    int nx = 0;
    int ny = 0;
    std::vector<std::uint8_t> rgb;  // north-up, as io/preview.hpp
    double highest_m = 0.0;
    double sea_share = 0.0;  // of its points, 0..1
};

inline constexpr int most_preview_cells = 200;  // on the longer side

// How many points the preview has from west to east and from south to north: the map's cells
// over max(nx, ny) / most_preview_cells, rounded, at least 2 and never more than the map has.
// Point k of n stands at the map's cell floor((k + 0.5) nx / n).
std::array<int, 2> preview_size(const MapConfig& map);

// The heights that generate_bedrock (sim/terrain.hpp) gives those cells, with every octave that
// the map will have: a small map of the same width would leave out those shorter than two of
// its wide cells. What lies between the points is not seen.
//
// Land is coloured by ramp_colour (io/preview.hpp) from 0 m to the highest point, times a light
// from the slopes between the points, taken 4 times as steep. Ground below 0 m is blue, darker
// down to 500 m of depth.
//
// config must pass check_config but for its edges. Throws std::invalid_argument for hills so
// small on a map so wide that the noise has no value (sim/noise.hpp); generate_bedrock does too.
MapPreview map_preview(const Config& config);

}  // namespace lm
