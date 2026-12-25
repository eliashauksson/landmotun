#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "core/parallel.hpp"
#include "io/config.hpp"
#include "session/map_preview.hpp"
#include "sim/terrain.hpp"

namespace {

using Size = std::array<int, 2>;

lm::Config check_64() { return lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml"); }

Size size_of(int nx, int ny) { return lm::preview_size({.width_m = 1000.0, .nx = nx, .ny = ny}); }

std::array<int, 3> pixel(const lm::MapPreview& preview, int row, int column) {
    const auto at = static_cast<std::size_t>(3 * (row * preview.nx + column));
    return {preview.rgb.at(at), preview.rgb.at(at + 1), preview.rgb.at(at + 2)};
}

bool is_blue(const std::array<int, 3>& rgb) { return rgb[2] > rgb[0] && rgb[2] > rgb[1]; }

}  // namespace

TEST_CASE("the preview has at most 200 points on the longer side", "[session][map_preview]") {
    CHECK(size_of(512, 512) == Size{200, 200});
    CHECK(size_of(1024, 256) == Size{200, 50});
    CHECK(size_of(100, 50) == Size{100, 50});
    CHECK(size_of(16384, 2) == Size{200, 2});
}

TEST_CASE("the preview keeps hills narrower than its points", "[session][map_preview]") {
    lm::Config config = check_64();
    config.map = {.width_m = 300000.0, .nx = 1024, .ny = 1024};
    config.terrain.base_wavelength_m = 2000.0;
    const lm::Field2D<double> z = lm::generate_bedrock(config);
    double highest = -1e9;
    for (int j = 0; j < 200; ++j) {
        for (int i = 0; i < 200; ++i) {
            highest = std::max(highest, z(static_cast<int>((i + 0.5) * 5.12),
                                          static_cast<int>((j + 0.5) * 5.12)));
        }
    }
    CHECK(highest > 0.0);
    CHECK(lm::map_preview(config).highest_m == highest);
}

TEST_CASE("the preview says how high the land is and how much is sea", "[session][map_preview]") {
    const lm::Config config = check_64();
    const lm::Field2D<double> z = lm::generate_bedrock(config);
    const auto heights = z.values();
    const auto sea = std::ranges::count_if(heights, [](double h) { return h < 0.0; });
    const lm::MapPreview preview = lm::map_preview(config);
    CHECK(preview.nx == 64);
    CHECK(preview.ny == 64);
    CHECK(preview.rgb.size() == 3 * 64 * 64);
    CHECK(preview.highest_m == *std::ranges::max_element(heights));
    CHECK(preview.sea_share == static_cast<double>(sea) / (64.0 * 64.0));
}

TEST_CASE("threads do not change the preview", "[session][map_preview]") {
    const lm::Config config = check_64();
    lm::set_thread_count(1);
    const lm::MapPreview alone = lm::map_preview(config);
    lm::set_thread_count(8);
    const lm::MapPreview shared = lm::map_preview(config);
    lm::set_thread_count(0);
    CHECK(alone.rgb == shared.rgb);
    CHECK(alone.highest_m == shared.highest_m);
}

TEST_CASE("a map without a cell size has no preview", "[session][map_preview]") {
    lm::Config config = check_64();
    config.map.width_m = std::numeric_limits<double>::denorm_min();
    CHECK_THROWS_AS(lm::map_preview(config), std::invalid_argument);
    CHECK_THROWS_AS(lm::generate_bedrock(config), std::invalid_argument);
}

TEST_CASE("the preview of flat land has one colour", "[session][map_preview]") {
    lm::Config config = check_64();
    config.terrain.relief_m = 0.0;
    const lm::MapPreview preview = lm::map_preview(config);
    CHECK(preview.highest_m == 0.0);
    CHECK(preview.sea_share == 0.0);
    bool alike = true;
    for (int k = 0; k < preview.nx * preview.ny; ++k) {
        alike = alike && pixel(preview, 0, k) == pixel(preview, 0, 0);
    }
    CHECK(alike);
}

TEST_CASE("the preview has north at the top and blue sea", "[session][map_preview]") {
    lm::Config config = check_64();
    for (std::uint64_t seed = 1; seed <= 50; ++seed) {
        config.terrain.seed = seed;
        const lm::Field2D<double> z = lm::generate_bedrock(config);
        if (z(0, 63) < 0.0 && z(0, 0) >= 0.0) {
            const lm::MapPreview preview = lm::map_preview(config);
            CHECK(is_blue(pixel(preview, 0, 0)));
            CHECK_FALSE(is_blue(pixel(preview, 63, 0)));
            return;
        }
    }
    FAIL("no seed from 1 to 50 has sea in the north-west corner and land in the south-west");
}
