#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/units.hpp"
#include "session/cell_card.hpp"
#include "sim/geology.hpp"

namespace {

constexpr int nx = 8;
constexpr int ny = 5;

using Rows = std::vector<std::array<std::string, 2>>;

lm::Field2D<double> field(double first, double by_i, double by_j) {
    lm::Field2D<double> values(nx, ny, 100.0, 20000.0, 30000.0);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            values(i, j) = first + by_i * i + by_j * j;
        }
    }
    return values;
}

// Whether the rock of the world made by hand is hard in this cell. In some cells it is not as in
// the cell (j, i), nor as in any neighbour.
bool made_hard(int i, int j) { return (3 * i + j) % 5 < 2; }

// 8 x 5 cells, set by hand, with other values in every cell. The cells with names below have
// what their names say; the rest is only there to be read by mistake.
constexpr lm::CellIndex bare{1, 1};
constexpr lm::CellIndex sea{3, 1};
constexpr lm::CellIndex lake{5, 2};
constexpr lm::CellIndex river{6, 3};
constexpr lm::CellIndex below_sea{2, 3};
constexpr lm::CellIndex outlet{7, 4};

lm::MapData made_map(bool layers) {
    lm::MapData map;
    map.elevation = field(300.0, 1.7, 11.3);
    map.world.bedrock = field(200.0, 1.3, 9.1);
    map.world.sediment = field(20.0, 1.1, 7.7);
    map.world.forcing = {.uplift_m_per_yr = 1e-3, .rain_m_per_yr = 1.0};
    auto water = std::make_shared<lm::GroundWater>();
    water->fill.filled = field(400.0, 1.9, 12.1);
    water->fill.lake_depth = field(0.0, 0.0, 0.0);
    water->fill.sea = lm::Field2D<std::uint8_t>(nx, ny, 100.0, 20000.0, 30000.0);
    water->fill.base_level = lm::Field2D<std::uint8_t>(nx, ny, 100.0, 20000.0, 30000.0);
    water->drainage.area_m2 = field(5e4, 1.1e4, 1.3e5);
    water->drainage.discharge_m3_s = field(0.05, 0.011, 0.13);
    water->routing.receiver = lm::Field2D<std::uint32_t>(nx, ny, 100.0, 20000.0, 30000.0);
    lm::Field2D<std::uint32_t>& receiver = water->routing.receiver;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            // To the west, and the first column to the south or north.
            receiver(i, j) = static_cast<std::uint32_t>(
                i > 0 ? receiver.index(i - 1, j) : receiver.index(0, j > 0 ? j - 1 : 1));
        }
    }
    const auto put = [](auto& values, lm::CellIndex at, auto value) {
        values(at.i, at.j) = value;
    };
    const auto flows_to = [&](lm::CellIndex from, lm::CellIndex to) {
        put(receiver, from, static_cast<std::uint32_t>(receiver.index(to.i, to.j)));
    };
    put(map.elevation, bare, 685.2);
    put(map.world.sediment, bare, 0.04);
    put(water->drainage.area_m2, bare, 1e4);
    put(water->drainage.discharge_m3_s, bare, 0.000317);
    flows_to(bare, {2, 2});

    put(map.elevation, sea, -120.4);
    put(water->fill.sea, sea, std::uint8_t{1});
    put(water->fill.base_level, sea, std::uint8_t{1});
    flows_to(sea, sea);

    put(water->fill.lake_depth, lake, 3.21);
    flows_to(lake, {5, 1});

    put(map.elevation, river, 9.96);
    put(map.world.sediment, river, 3.42);
    put(water->drainage.area_m2, river, 3.4123e9);
    put(water->drainage.discharge_m3_s, river, 12.3);
    flows_to(river, {7, 2});

    put(map.elevation, below_sea, -9.94);
    flows_to(below_sea, {1, 4});

    put(map.elevation, outlet, 1234.6);
    put(water->fill.base_level, outlet, std::uint8_t{1});
    flows_to(outlet, outlet);

    if (layers) {
        map.world.uplift_factor = field(0.1, 0.013, 0.09);
        put(map.world.uplift_factor, bare, 1.0);
        map.world.floor_width_m = field(300.0, 3.0, 17.0);
        put(map.world.floor_width_m, bare, 0.0);
        put(map.world.floor_width_m, river, 125.4);
        lm::Geology& rock = map.world.geology;
        rock.layer_thickness_m = 10.0;
        rock.hard_fraction = 0.5;
        rock.hard_k_factor = 0.4;
        rock.offset_m = field(0.0, 0.0, 0.0);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const std::size_t k = rock.offset_m.index(i, j);
                rock.offset_m(i, j) = static_cast<double>(k) / 10.0;
                while (lm::is_hard_rock(lm::rock_k_factor_at(map.world.bedrock, rock, k)) !=
                       made_hard(i, j)) {
                    rock.offset_m(i, j) += rock.layer_thickness_m;
                }
            }
        }
    }
    map.water = std::move(water);
    return map;
}

// The lines of exact_values, in their order.
std::vector<std::pair<std::string, std::string>> values_of(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> values;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        const std::size_t at = line.find(" = ");
        REQUIRE(at != std::string::npos);
        values.emplace_back(line.substr(0, at), line.substr(at + 3));
    }
    return values;
}

}  // namespace

TEST_CASE("the card says what a cell holds", "[session][cell_card]") {
    const lm::MapData map = made_map(true);

    const lm::CellCard on_rock = lm::cell_card(map, bare, {21540.0, 29960.0});
    CHECK(on_rock.title == "685 m high");
    CHECK(on_rock.rows == Rows{{"ground", "bare rock"},
                               {"rock", "soft"},
                               {"drains", "0.010 km²"},
                               {"water", "0.32 litres/s"},
                               {"flows", "to the north-east"},
                               {"valley floor", "none"},
                               {"rises", "1.0 mm/yr"},
                               {"place", "21.5, 30.0 km"}});

    const lm::CellCard on_river = lm::cell_card(map, river, {20650.0, 30350.0});
    CHECK(on_river.title == "10 m high");
    // Uplift: 0.1 + 6 x 0.013 + 3 x 0.09 = 0.448 of 1 mm.
    CHECK(on_river.rows == Rows{{"ground", "3.4 m of sediment"},
                                {"rock", "hard"},
                                {"drains", "3,400 km²"},
                                {"water", "12 m³/s"},
                                {"flows", "to the south-east"},
                                {"valley floor", "125 m wide"},
                                {"rises", "0.45 mm/yr"},
                                {"place", "20.6, 30.4 km"}});
}

TEST_CASE("the card's title says what water stands on a cell", "[session][cell_card]") {
    const lm::MapData map = made_map(true);
    const auto card = [&map](lm::CellIndex cell) { return lm::cell_card(map, cell, {}); };
    const auto flows = [&card](lm::CellIndex cell) { return card(cell).rows.at(4).at(1); };
    CHECK(card(sea).title == "sea, 120 m deep");
    CHECK(flows(sea) == "ends in the sea");
    CHECK(card(lake).title == "lake, 3.2 m deep");
    CHECK(flows(lake) == "to the south");
    CHECK(card(below_sea).title == "9.9 m below the sea, dry");
    CHECK(flows(below_sea) == "to the north-west");
    CHECK(card(outlet).title == "1,235 m high");
    CHECK(flows(outlet) == "leaves the map");
    CHECK(card(outlet).rows.at(6).at(1) == "0 mm/yr");
}

TEST_CASE("the card counts depths and heights from a sea that moves", "[session][cell_card]") {
    lm::MapData map = made_map(true);
    const auto card_at = [&map](lm::CellIndex cell, double z_m) {
        map.elevation(cell.i, cell.j) = z_m;
        return lm::cell_card(map, cell, {});
    };
    const auto over_the_sea = [](const lm::CellCard& card) {
        const auto row = std::ranges::find_if(
            card.rows, [](const auto& each) { return each.at(0) == "over the sea"; });
        return row == card.rows.end() ? std::string("no row") : row->at(1);
    };
    const lm::CellCard fixed = card_at(bare, 20.0);
    CHECK(fixed.title == "20 m high");
    CHECK(over_the_sea(fixed) == "no row");

    map.world.sea = {120.0, 80'000.0, 10'000.0, 10'000.0};
    map.world.time_s = 40'000.0 * lm::seconds_per_year;
    auto water = std::make_shared<lm::GroundWater>(*map.water);
    water->fill.sea_level_m = -60.0;
    map.water = water;

    const lm::CellCard on_sea = card_at(sea, -100.0);
    CHECK(on_sea.title == "sea, 40 m deep");
    CHECK(over_the_sea(on_sea) == "no row");
    const lm::CellCard between = card_at(bare, -39.0);
    CHECK(between.title == "-39 m high");
    CHECK(over_the_sea(between) == "21 m");
    const lm::CellCard land = card_at(bare, 20.0);
    CHECK(land.title == "20 m high");
    CHECK(over_the_sea(land) == "80 m");
    CHECK(land.rows.size() == fixed.rows.size() + 1);
    CHECK(land.rows.front().at(0) == "over the sea");
    const lm::CellCard below = card_at(bare, -80.0);
    CHECK(below.title == "20 m below the sea, dry");
    CHECK(over_the_sea(below) == "no row");
    const lm::CellCard on_lake = lm::cell_card(map, lake, {});
    CHECK(on_lake.title == "lake, 3.2 m deep");
    CHECK(over_the_sea(on_lake) == "no row");
}

TEST_CASE("the card says how fast ground sinks", "[session][cell_card]") {
    lm::MapData map = made_map(true);
    map.world.uplift_factor(river.i, river.j) = -0.5;
    map.world.uplift_factor(outlet.i, outlet.j) = -0.5;  // dry, and it sinks as well
    const auto moves = [&map](lm::CellIndex cell) {
        return lm::cell_card(map, cell, {}).rows.at(6);
    };
    const auto exact = [&map](lm::CellIndex cell) {
        for (const auto& [name, value] : values_of(lm::exact_values(map, cell))) {
            if (name == "uplift_m_per_yr") {
                return value;
            }
        }
        return std::string("missing");
    };
    const std::array<std::string, 2> half{"sinks", "0.50 mm/yr"};
    CHECK(moves(river) == half);
    CHECK(moves(outlet) == half);
    CHECK(moves(bare).at(0) == "rises");
    CHECK(exact(river) == "-0.0005");

    // Without uplift nothing sinks, and nothing reads "-0".
    map.world.forcing.uplift_m_per_yr = 0.0;
    const std::array<std::string, 2> still{"rises", "0 mm/yr"};
    CHECK(moves(river) == still);
    CHECK(moves(outlet) == still);
    CHECK(exact(river) == "0.0");
    CHECK(exact(outlet) == "0.0");
}

TEST_CASE("a world without layers has a shorter card", "[session][cell_card]") {
    const lm::MapData map = made_map(false);
    const lm::CellCard card = lm::cell_card(map, river, {20650.0, 30350.0});
    CHECK(card.rows == Rows{{"ground", "3.4 m of sediment"},
                            {"drains", "3,400 km²"},
                            {"water", "12 m³/s"},
                            {"flows", "to the south-east"},
                            {"valley floor", "none"},
                            {"rises", "1.0 mm/yr"},
                            {"place", "20.6, 30.4 km"}});
    std::string names;
    for (const auto& [name, value] : values_of(lm::exact_values(map, river))) {
        names += name + " ";
    }
    CHECK(names ==
          "cell_i cell_j elevation_m bedrock_m sediment_m lake_depth_m drainage_area_m2 "
          "discharge_m3_s receiver_i receiver_j uplift_m_per_yr ");
}

TEST_CASE("the exact values read back to the same doubles", "[session][cell_card]") {
    const lm::MapData map = made_map(true);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            CAPTURE(i, j);
            const auto values = values_of(lm::exact_values(map, {i, j}));
            auto next = values.begin();
            const auto same = [&values, &next](const char* name, double expected) {
                REQUIRE(next != values.end());
                const auto& [said, value] = *next++;
                CAPTURE(value, expected);
                CHECK(said == name);
                double read = 0.0;
                const char* end = value.data() + value.size();
                const auto [after, error] = std::from_chars(value.data(), end, read);
                CHECK((error == std::errc{} && after == end));
                CHECK(std::bit_cast<std::uint64_t>(read) == std::bit_cast<std::uint64_t>(expected));
            };
            const lm::GroundWater& water = *map.water;
            same("cell_i", i);
            same("cell_j", j);
            same("elevation_m", map.elevation(i, j));
            same("bedrock_m", map.world.bedrock(i, j));
            same("sediment_m", map.world.sediment(i, j));
            same("lake_depth_m", water.fill.lake_depth(i, j));
            same("drainage_area_m2", water.drainage.area_m2(i, j));
            same("discharge_m3_s", water.drainage.discharge_m3_s(i, j));
            same("receiver_i", water.routing.receiver(i, j) % nx);
            same("receiver_j", water.routing.receiver(i, j) / nx);
            same("floor_width_m", map.world.floor_width_m(i, j));
            const bool dry_outlet = i == outlet.i && j == outlet.j;
            same("uplift_m_per_yr", dry_outlet ? 0.0 : 1e-3 * map.world.uplift_factor(i, j));
            same("hard_rock", made_hard(i, j) ? 1.0 : 0.0);
            CHECK(next == values.end());
        }
    }
}
