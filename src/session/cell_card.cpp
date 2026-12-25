#include "session/cell_card.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <utility>

#include "core/number_text.hpp"
#include "core/sea_level.hpp"
#include "io/toml_write.hpp"
#include "session/pace.hpp"
#include "sim/flow.hpp"
#include "sim/geology.hpp"
#include "sim/uplift.hpp"

namespace lm {
namespace {

constexpr double bare_below_m = 0.05;  // what would read "0.0 m of sediment"

std::string fixed(double value, int decimals) {
    char text[64];
    std::snprintf(text, sizeof text, "%.*f", decimals, value);
    return text;
}

// 3.42 -> "3.4", 1234.5 -> "1,235".
std::string metres(double value) {
    const std::string tenths = fixed(value, 1);
    return tenths.size() <= 3 ? tenths : years_text(std::round(value));
}

// With both digits, also where the second is 0: "0.010", "1.0", "12", "3,400". For value >= 0.
std::string with_two_digits(double value) {
    const double rounded = two_digits(value);
    if (rounded == 0.0 || rounded >= 10.0) {
        return years_text(rounded);
    }
    // two_digits gives the double nearest to 0.01, whose logarithm may fall just short of -2.
    const int place = static_cast<int>(std::floor(std::log10(rounded) + 1e-9));
    return fixed(rounded, 1 - place);
}

const char* direction_words(FlowDirection direction) {
    switch (direction) {
        case FlowDirection::north: return "to the north";
        case FlowDirection::north_east: return "to the north-east";
        case FlowDirection::east: return "to the east";
        case FlowDirection::south_east: return "to the south-east";
        case FlowDirection::south: return "to the south";
        case FlowDirection::south_west: return "to the south-west";
        case FlowDirection::west: return "to the west";
        case FlowDirection::north_west: return "to the north-west";
        case FlowDirection::none: break;
    }
    return "leaves the map";
}

// Metres a year, as the cell rises at the world's rate.
double rise_m_per_yr(const MapData& map, std::size_t k) {
    return CellRise(map.world.forcing.uplift_m_per_yr, map.world.uplift_factor,
                    map.water->fill)(k);
}

bool in_hard_rock(const World& world, std::size_t k) {
    return is_hard_rock(rock_k_factor_at(world.bedrock, world.geology, k));
}

std::string title(const MapData& map, CellIndex cell) {
    const double z = map.elevation.at(cell.i, cell.j);
    const double lake_m = map.water->fill.lake_depth.at(cell.i, cell.j);
    if (map.water->fill.sea.at(cell.i, cell.j) != 0) {
        return "sea, " + metres(sea_level_m - z) + " m deep";
    }
    if (lake_m > 0.0) {
        return "lake, " + metres(lake_m) + " m deep";
    }
    return z < sea_level_m ? metres(sea_level_m - z) + " m below the sea, dry"
                           : metres(z) + " m high";
}

std::string water_text(double discharge_m3_s) {
    return discharge_m3_s < 1.0 ? with_two_digits(1000.0 * discharge_m3_s) + " litres/s"
                                : with_two_digits(discharge_m3_s) + " m³/s";
}

}  // namespace

CellCard cell_card(const MapData& map, CellIndex cell, WorldPoint spot) {
    const auto [i, j] = cell;
    const World& world = map.world;
    const std::size_t k = map.elevation.index(i, j);
    CellCard card{.title = title(map, cell), .rows = {}};
    const auto row = [&card](const char* what, std::string value) {
        card.rows.push_back({what, std::move(value)});
    };
    const double sediment = world.sediment.at(i, j);
    row("ground", sediment < bare_below_m ? "bare rock" : metres(sediment) + " m of sediment");
    if (!world.geology.uniform()) {
        row("rock", in_hard_rock(world, k) ? "hard" : "soft");
    }
    row("drains", with_two_digits(map.water->drainage.area_m2.at(i, j) / 1e6) + " km²");
    row("water", water_text(map.water->drainage.discharge_m3_s.at(i, j)));
    const FlowDirection flow = flow_direction(map.water->routing.receiver, i, j);
    const bool sea = map.water->fill.sea.at(i, j) != 0;
    row("flows", flow == FlowDirection::none && sea ? "ends in the sea" : direction_words(flow));
    const double floor = world.floor_width_m.empty() ? 0.0 : world.floor_width_m.at(i, j);
    row("valley floor", floor > 0.0 ? years_text(std::round(floor)) + " m wide" : "none");
    row("rises", with_two_digits(1000.0 * rise_m_per_yr(map, k)) + " mm/yr");
    row("place", fixed(spot.x / 1000.0, 1) + ", " + fixed(spot.y / 1000.0, 1) + " km");
    return card;
}

std::string exact_values(const MapData& map, CellIndex cell) {
    const auto [i, j] = cell;
    const World& world = map.world;
    const GroundWater& water = *map.water;
    const std::size_t k = map.elevation.index(i, j);
    std::string text;
    const auto line = [&text](std::string_view name, const std::string& value) {
        text += std::string(name) + " = " + value + "\n";
    };
    const auto exact = [&line](std::string_view name, double value) {
        line(name, python_float(value));
    };
    line("cell_i", std::to_string(i));
    line("cell_j", std::to_string(j));
    exact("elevation_m", map.elevation.at(i, j));
    exact("bedrock_m", world.bedrock.at(i, j));
    exact("sediment_m", world.sediment.at(i, j));
    exact("lake_depth_m", water.fill.lake_depth.at(i, j));
    exact("drainage_area_m2", water.drainage.area_m2.at(i, j));
    exact("discharge_m3_s", water.drainage.discharge_m3_s.at(i, j));
    const std::uint32_t receiver = water.routing.receiver.at(i, j);
    const auto across = static_cast<std::uint32_t>(map.elevation.nx());
    line("receiver_i", std::to_string(receiver % across));
    line("receiver_j", std::to_string(receiver / across));
    if (!world.floor_width_m.empty()) {
        exact("floor_width_m", world.floor_width_m.at(i, j));
    }
    exact("uplift_m_per_yr", rise_m_per_yr(map, k));
    if (!world.geology.uniform()) {
        line("hard_rock", in_hard_rock(world, k) ? "1" : "0");
    }
    return text;
}

}  // namespace lm
