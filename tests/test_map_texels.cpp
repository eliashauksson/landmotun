#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/parallel.hpp"
#include "core/river_lines.hpp"
#include "core/view3d.hpp"
#include "detail/channels.hpp"
#include "detail/map_texels.hpp"
#include "io/config.hpp"
#include "same_texels.hpp"
#include "session/map_data.hpp"
#include "sim/geology.hpp"

using lm::Field2D;
using lm::MapTexels;

namespace {

// A map of 4 x 3 cells whose fields all differ, cell by cell: sea in the west, a lake of two
// cells, and every cell's receiver the one to its west.
struct Small {
    Field2D<double> z{4, 3, 10.0, 100.0, 200.0};
    lm::DepressionFill fill;
    Field2D<double> area{4, 3, 10.0, 100.0, 200.0};
    Field2D<std::uint32_t> receiver{4, 3, 10.0, 100.0, 200.0};
    Field2D<double> uplift{4, 3, 10.0, 100.0, 200.0};
    Field2D<double> sediment{4, 3, 10.0, 100.0, 200.0};
    Field2D<double> k_factor{4, 3, 10.0, 100.0, 200.0};
    Field2D<double> gravel{4, 3, 10.0, 100.0, 200.0};
    double discharge_per_m2 = 3e-8;
    double colours_from_m = -120.0;

    Small() {
        fill.lake_depth = Field2D<double>(4, 3, 10.0, 100.0, 200.0);
        fill.sea = Field2D<std::uint8_t>(4, 3, 10.0, 100.0, 200.0);
        fill.sea_level_m = -7.0;
        for (std::size_t k = 0; k < z.size(); ++k) {
            const auto v = static_cast<double>(k);
            z.values()[k] = 40.1 - v * v;
            area.values()[k] = 100.0 + 7.3 * v;
            receiver.values()[k] = static_cast<std::uint32_t>(k % 4 == 0 ? k : k - 1);
            uplift.values()[k] = 0.9 - 0.13 * v;
            sediment.values()[k] = 0.3 * v;
            k_factor.values()[k] = 1.0 + 0.1 * v;
            gravel.values()[k] = v / 11.0;
        }
        for (const int j : {0, 1, 2}) {
            fill.sea(0, j) = 1;
        }
        fill.lake_depth(2, 1) = 2.5;
        fill.lake_depth(3, 1) = 1.5;
        fill.lake_depth(1, 2) = 0.1;  // too shallow to be drawn
        k_factor(3, 2) = 0.4;
        k_factor(1, 0) = 1.0 - 1e-12;  // 1 as a float, and yet hard rock
    }

    MapTexels texels() const {
        return lm::map_texels(z, fill, area, receiver, uplift, sediment, k_factor,
                              discharge_per_m2, gravel, colours_from_m);
    }
};

std::vector<float> floats(const Field2D<double>& field) {
    std::vector<float> out;
    for (const double v : field.values()) {
        out.push_back(static_cast<float>(v));
    }
    return out;
}

}  // namespace

TEST_CASE("map texels: each array holds its own field", "[map_texels]") {
    REQUIRE(lm::min_drawn_depth_m > 0.1);
    const Small map;
    const MapTexels texels = map.texels();
    CHECK(texels.extent.nx == 4);
    CHECK(texels.extent.ny == 3);
    CHECK(texels.extent.dx == 10.0);
    CHECK(texels.extent.origin_x == 100.0);
    CHECK(texels.extent.origin_y == 200.0);
    CHECK(texels.heights.min_m == 40.1 - 121.0);
    CHECK(texels.heights.max_m == 40.1);
    CHECK(texels.area_max_m2 == 100.0 + 7.3 * 11.0);
    CHECK(texels.discharge_per_m2 == 3e-8);
    CHECK(texels.sea_level_m == -7.0);
    CHECK(texels.colours_from_m == -120.0);
    CHECK_FALSE(texels.same_uplift);
    CHECK(texels.elevation == floats(map.z));
    CHECK(texels.area == floats(map.area));
    CHECK(texels.uplift == floats(map.uplift));
    CHECK(texels.sediment == floats(map.sediment));
    CHECK(texels.water == std::vector<float>{-1, 0, 0, 0,      //
                                             -1, 0, 2.5, 1.5,  //
                                             -1, 0, 0, 0});
    CHECK(texels.hardness == std::vector<float>{0, 1, 0, 0,  //
                                                0, 0, 0, 0,  //
                                                0, 0, 0, 1});
    for (std::size_t k = 0; k < texels.gravel.size(); ++k) {
        const long share = std::lround(255.0 * static_cast<double>(k) / 11.0);
        CHECK(long{texels.gravel[k]} == share);
    }
    // One cell west, or to itself, with the water of both.
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 4; ++i) {
            const auto water = [&](int at) {
                return static_cast<double>(texels.water[static_cast<std::size_t>(4 * j + at)]);
            };
            INFO("cell " << i << ", " << j);
            const std::uint8_t link =
                lm::river_link_byte(i == 0 ? 0 : -1, 0, water(i), water(std::max(i - 1, 0)));
            CHECK(int{texels.links(i, j)} == int{link});
        }
    }
    const Field2D<float> nearby = lm::nearby_river_areas(texels.links, map.area);
    CHECK(std::ranges::equal(texels.nearby.values(), nearby.values()));
}

TEST_CASE("map texels: what a map lacks has no array", "[map_texels]") {
    Small map;
    map.uplift = {};
    map.k_factor = {};
    map.gravel = {};
    const MapTexels texels = map.texels();
    CHECK(texels.uplift.empty());
    CHECK(texels.hardness.empty());
    // Gravel has one all the same: the 3D view's tiles must meet it.
    CHECK(texels.gravel == std::vector<std::uint8_t>(12, 0));
}

TEST_CASE("map texels: what cannot be drawn is refused", "[map_texels]") {
    const auto refuses = [](auto change) {
        Small map;
        change(map);
        CHECK_THROWS_AS(map.texels(), std::invalid_argument);
    };
    CHECK_NOTHROW(Small().texels());
    refuses([](Small& map) { map.z = {}; });
    refuses([](Small& map) { map.sediment = Field2D<double>(3, 4, 10.0); });
    refuses([](Small& map) { map.gravel = Field2D<double>(4, 2, 10.0); });
    refuses([](Small& map) { map.z(2, 2) = 1e39; });  // finite, but not as a float
    refuses([](Small& map) { map.receiver(1, 1) = 12; });
    refuses([](Small& map) { map.receiver(3, 1) = 5; });  // two cells off
    refuses([](Small& map) { map.discharge_per_m2 = -1e-9; });
    refuses([](Small& map) { map.colours_from_m = std::numeric_limits<double>::infinity(); });
}

// More cells than one thread takes at once.
TEST_CASE("map texels: a world's are made from it alike by any threads", "[map_texels][parallel]") {
    lm::Config config = lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml");
    config.map.nx = 192;
    config.map.ny = 160;
    config.sea.fall_m = 120.0;
    config.geology.hard_fraction = 0.5;
    config.geology.layer_thickness_m = 50.0;
    config.geology.hard_k_factor = 0.2;
    lm::MapData map = lm::generate_map(config);
    map.world.floor_width_m = Field2D<double>(192, 160, config.map.dx_m());
    map.world.floor_width_m.fill(2.5 * config.map.dx_m());
    map.world.river_cut_m_per_yr = Field2D<double>(192, 160, config.map.dx_m());
    // A new world has neither floors nor sediment, and so no gravel.
    for (std::size_t k = 0; k < map.world.sediment.size(); ++k) {
        map.world.sediment.values()[k] = static_cast<double>(k % 97) / 48.0;
    }
    lm::set_thread_count(1);
    const MapTexels alone = lm::texels_of(map, false);
    lm::set_thread_count(8);
    const MapTexels shared = lm::texels_of(map, false);
    const MapTexels later = lm::texels_of(map, true);
    lm::set_thread_count(0);
    REQUIRE(same_texels(alone, shared));

    // The world's own fields, each in its place.
    CHECK(alone.elevation == floats(map.elevation));
    CHECK(alone.sediment == floats(map.world.sediment));
    CHECK(alone.uplift == floats(map.world.uplift_factor));
    CHECK(alone.area == floats(map.water->drainage.area_m2));
    CHECK(alone.discharge_per_m2 == map.water->discharge_per_m2());
    CHECK(alone.colours_from_m == -120.0);
    const Field2D<double> gravel = lm::cell_gravels(lm::detail_of(map));
    REQUIRE(*std::ranges::max_element(gravel.values()) > 0.0);
    const Field2D<double> k_factor = lm::rock_k_factor(map.world.bedrock, map.world.geology);
    REQUIRE(k_factor.size() == alone.gravel.size());
    REQUIRE(alone.hardness.size() == alone.gravel.size());
    REQUIRE(std::ranges::count(alone.hardness, 1.0f) > 0);
    std::size_t differing = 0;
    for (std::size_t k = 0; k < alone.gravel.size(); ++k) {
        const long share = std::lround(255.0f * static_cast<float>(gravel.values()[k]));
        differing += alone.gravel[k] != share ? 1u : 0u;
        differing += (alone.hardness[k] == 1.0f) != (k_factor.values()[k] < 1.0) ? 1u : 0u;
    }
    CHECK(differing == 0);

    // A picture of a run is the same without the uplift map.
    CHECK(later.same_uplift);
    CHECK(later.uplift.empty());
    MapTexels rest = alone;
    rest.uplift.clear();
    rest.same_uplift = true;
    CHECK(same_texels(later, rest));
}
