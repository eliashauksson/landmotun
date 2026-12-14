#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "io/config.hpp"
#include "io/heights.hpp"
#include "sim/uplift.hpp"
#include "sim/world.hpp"

namespace {

namespace fs = std::filesystem;

fs::path write_doubles(const std::string& name, const std::vector<double>& values) {
    const fs::path path = fs::path(LM_TEST_TMP_DIR) / name;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(values.data()),
              static_cast<std::streamsize>(values.size() * sizeof(double)));
    return path;
}

}  // namespace

TEST_CASE("a heights file is read with the south row first") {
    const fs::path path = write_doubles("heights-order.f64", {1.0, 2.0, 3.0, 4.0, 5.0, -6.5});
    lm::Field2D<double> heights(3, 2, 100.0);
    lm::read_heights(path, heights);
    CHECK(heights(0, 0) == 1.0);
    CHECK(heights(2, 0) == 3.0);
    CHECK(heights(0, 1) == 4.0);
    CHECK(heights(2, 1) == -6.5);
}

TEST_CASE("written heights are read back bit for bit") {
    const fs::path path = fs::path(LM_TEST_TMP_DIR) / "heights-written.f64";
    lm::Field2D<double> heights(3, 2, 100.0);
    for (std::size_t k = 0; k < heights.size(); ++k) {
        heights.values()[k] = -1.0 / (3.0 + static_cast<double>(k));
    }
    lm::write_heights(path, heights);
    lm::Field2D<double> back(3, 2, 100.0);
    lm::read_heights(path, back);
    for (std::size_t k = 0; k < heights.size(); ++k) {
        CHECK(back.values()[k] == heights.values()[k]);
    }
    CHECK_THROWS_AS(lm::write_heights(fs::path(LM_TEST_TMP_DIR) / "no-folder" / "a", heights),
                    std::runtime_error);
}

TEST_CASE("a heights file of the wrong size, or not there, is refused") {
    lm::Field2D<double> heights(3, 2, 100.0);
    const fs::path five = write_doubles("heights-short.f64", std::vector<double>(5, 1.0));
    const fs::path seven = write_doubles("heights-long.f64", std::vector<double>(7, 1.0));
    CHECK_THROWS_AS(lm::read_heights(five, heights), std::runtime_error);
    CHECK_THROWS_AS(lm::read_heights(seven, heights), std::runtime_error);
    CHECK_THROWS_AS(lm::read_heights(fs::path(LM_TEST_TMP_DIR) / "no-such.f64", heights),
                    std::runtime_error);
}

TEST_CASE("a heights file with a value that is not finite is refused") {
    lm::Field2D<double> heights(2, 2, 100.0);
    for (const double bad : {std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity()}) {
        const fs::path path = write_doubles("heights-bad.f64", {1.0, 2.0, bad, 4.0});
        CHECK_THROWS_AS(lm::read_heights(path, heights), std::runtime_error);
    }
}

TEST_CASE("a world on given ground makes its uplift map from that ground") {
    const lm::Config config = lm::load_config(fs::path(LM_SOURCE_DIR) / "configs" / "check-64.toml");
    lm::Field2D<double> ground(config.map.nx, config.map.ny, config.map.dx_m());
    for (int j = 0; j < ground.ny(); ++j) {
        for (int i = 0; i < ground.nx(); ++i) {
            ground(i, j) = static_cast<double>(i) - 20.0;  // sea in the west
        }
    }
    const lm::World world = lm::world_on_ground(config, ground);
    const lm::Field2D<double> expected =
        lm::make_uplift_factor(ground, config.boundary, config.uplift);
    for (std::size_t k = 0; k < ground.size(); ++k) {
        REQUIRE(world.bedrock.values()[k] == ground.values()[k]);
        REQUIRE(world.sediment.values()[k] == 0.0);
        REQUIRE(world.uplift_factor.values()[k] == expected.values()[k]);
    }
}
