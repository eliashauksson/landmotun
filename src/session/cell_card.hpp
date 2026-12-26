#pragma once

// What the app's pinned card says about one cell: rounded for reading, and every value exactly
// for a script. All of it from the double fields.

#include <array>
#include <string>
#include <vector>

#include "core/view2d.hpp"
#include "session/map_data.hpp"

namespace lm {

struct CellCard {
    std::string title;  // the height, or what water stands here and how deep
    std::vector<std::array<std::string, 2>> rows;  // what, and its value

    bool operator==(const CellCard&) const = default;
};

// cell must be of the map; spot is the place that was clicked in it. Heights and depths have
// whole metres from 10 m and a tenth below, widths whole metres, and areas, flows and rates two
// digits. The title counts dry ground's height from 0, as the legend does. Where the sea moves,
// such ground has a first row "over the sea" with its height over the level of the moment;
// ground below that level has none. A world of uniform rock has no row "rock".
CellCard cell_card(const MapData& map, CellIndex cell, WorldPoint spot);

// Every value of the cell, a line each: "elevation_m = 685.25". The names end in the unit. Each
// number has all the digits that give back the same double (python_float). A layer that the
// world lacks is left out.
std::string exact_values(const MapData& map, CellIndex cell);

}  // namespace lm
