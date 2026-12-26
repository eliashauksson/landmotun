#pragma once

// The picture on the app's New map page: a new map's land before any erosion. Its light and its
// pixels serve the pictures of saved worlds too (world_files.hpp).

#include <array>
#include <cstdint>
#include <vector>

#include "core/colour_scales.hpp"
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
// Land is coloured by ramp_colour (io/preview.hpp) from 0 m to the highest point, in THE LIGHT ON
// A SMALL PICTURE. Ground below 0 m is blue, darker down to 500 m of depth.
//
// config must pass check_config but for its edges. Throws std::invalid_argument, as
// generate_bedrock does, for a map so narrow or wide that its cells have no width or no place.
MapPreview map_preview(const Config& config);

// THE LIGHT ON A SMALL PICTURE of a map, this one's and world_picture's (world_files.hpp): the
// hillshade of the heights at its points, whose cell size is the distance between two points over
// picture_steeper, which makes the slopes so much steeper. Then picture_light of that shade.
inline constexpr double picture_steeper = 4.0;
double picture_light(double shade);

// Appends a pixel of this colour in this light.
void add_pixel(std::vector<std::uint8_t>& rgb, const Rgb& colour, double light);

}  // namespace lm
