#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "io/pgm16.hpp"
#include "io/preview.hpp"

namespace {

namespace fs = std::filesystem;

// 3 x 2 with distinct values; (0, 0) is lowest and (2, 1) highest.
lm::Field2D<double> sample_field() {
    lm::Field2D<double> f(3, 2, 10.0, 5.0, -5.0);
    const double values[] = {-100.0, -20.0, 0.0, 40.0, 70.0, 300.0};
    std::size_t k = 0;
    for (double& v : f.values()) {
        v = values[k++];
    }
    return f;
}

}  // namespace

TEST_CASE("quantise16: ends of the range and error bound", "[io][preview]") {
    const lm::Field2D<double> f = sample_field();
    const lm::Quantised16 q = lm::quantise16(f);

    CHECK(q.offset == -100.0);
    CHECK(q.scale == 400.0 / 65535.0);
    CHECK(q.codes(0, 0) == 0);
    CHECK(q.codes(2, 1) == 65535);
    CHECK(q.codes.dx() == 10.0);
    CHECK(q.codes.origin_x() == 5.0);
    CHECK(q.codes.origin_y() == -5.0);
    for (int j = 0; j < f.ny(); ++j) {
        for (int i = 0; i < f.nx(); ++i) {
            const double back = q.offset + q.scale * q.codes(i, j);
            CHECK(std::abs(back - f(i, j)) <= 0.5 * q.scale + 1e-12);
        }
    }
}

TEST_CASE("quantise16: a flat field still has a usable scale", "[io][preview]") {
    const lm::Field2D<double> f(4, 4, 1.0, 0.0, 0.0, 12.5);
    const lm::Quantised16 q = lm::quantise16(f);
    CHECK(q.scale == 1.0);
    CHECK(q.offset == 12.5);
    for (const std::uint16_t code : q.codes.values()) {
        CHECK(code == 0);
    }
    const fs::path path = fs::path(LM_TEST_TMP_DIR) / "preview_flat.pgm";
    CHECK_NOTHROW(lm::write_height_pgm(path, f));
    CHECK(fs::exists(lm::pgm16_sidecar_path(path)));
}

TEST_CASE("grey_pixels: north-up, clamped", "[io][preview]") {
    lm::Field2D<double> f(2, 2, 1.0);
    f(0, 0) = -1.0;
    f(1, 0) = 0.0;
    f(0, 1) = 1.0;
    f(1, 1) = 2.0;
    CHECK(lm::grey_pixels(f) == std::vector<std::uint8_t>{255, 255, 0, 0});
    f(0, 1) = 0.2;
    CHECK(lm::grey_pixels(f) == std::vector<std::uint8_t>{51, 255, 0, 0});
}

TEST_CASE("colour_pixels: ramp ends, shading and orientation", "[io][preview]") {
    const lm::Field2D<double> z = sample_field();
    const lm::Field2D<double> full(3, 2, 10.0, 0.0, 0.0, 1.0);
    const auto lit = lm::colour_pixels(z, full);
    REQUIRE(lit.size() == 18);

    // Highest cell (2, 1) is the last pixel of the top row: near white.
    CHECK(lit[6] == 247);
    CHECK(lit[7] == 247);
    CHECK(lit[8] == 247);
    // Lowest cell (0, 0) is the first pixel of the bottom row: dark green.
    CHECK(lit[9] == 51);
    CHECK(lit[10] == 97);
    CHECK(lit[11] == 61);

    const lm::Field2D<double> dark(3, 2, 10.0, 0.0, 0.0, 0.0);
    for (const std::uint8_t byte : lm::colour_pixels(z, dark)) {
        CHECK(byte == 0);
    }
}

TEST_CASE("preview: bad input is rejected", "[io][preview]") {
    lm::Field2D<double> f = sample_field();
    const lm::Field2D<double> wrong_size(2, 3, 10.0);
    CHECK_THROWS_AS(lm::colour_pixels(f, wrong_size), std::invalid_argument);
    CHECK_THROWS_AS(lm::quantise16(lm::Field2D<double>{}), std::invalid_argument);
    f(1, 1) = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_AS(lm::quantise16(f), std::invalid_argument);
    CHECK_THROWS_AS(lm::grey_pixels(f), std::invalid_argument);
}

TEST_CASE("write_exports: the files and their sidecars", "[io][preview]") {
    const fs::path dir = fs::path(LM_TEST_TMP_DIR) / "preview_exports" / "nested";
    fs::remove_all(dir.parent_path());
    const lm::Field2D<double> z = sample_field();
    const lm::Field2D<double> shade(3, 2, 10.0, 5.0, -5.0, 0.5);
    const lm::Field2D<double> bare(3, 2, 10.0, 5.0, -5.0, 0.0);
    const std::vector<fs::path> without{dir / "ground.pgm", dir / "ground.toml",
                                        dir / "hillshade.png", dir / "colour.png",
                                        dir / "config.toml"};

    CHECK(lm::write_exports(dir, z, bare, shade, "text = 1\n") == without);
    CHECK_FALSE(fs::exists(dir / "sediment.pgm"));
    std::ifstream in(dir / "config.toml", std::ios::binary);
    const std::string config_text{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    CHECK(config_text == "text = 1\n");

    // Sediment on one cell: its thickness is exported too.
    lm::Field2D<double> sediment = bare;
    sediment(1, 1) = 2.5;
    std::vector<fs::path> with = without;
    with.push_back(dir / "sediment.pgm");
    with.push_back(dir / "sediment.toml");
    const std::vector<fs::path> written = lm::write_exports(dir, z, sediment, shade, "text = 1\n");
    CHECK(written == with);
    for (const fs::path& path : written) {
        CHECK(fs::file_size(path) > 0);
    }
    // A later export without sediment leaves none behind.
    CHECK(lm::write_exports(dir, z, bare, shade, "text = 1\n") == without);
    CHECK_FALSE(fs::exists(dir / "sediment.pgm"));
    CHECK_FALSE(fs::exists(dir / "sediment.toml"));
}

TEST_CASE("write_exports: bad fields create nothing", "[io][preview]") {
    const fs::path dir = fs::path(LM_TEST_TMP_DIR) / "preview_exports_bad";
    fs::remove_all(dir);
    const lm::Field2D<double> z = sample_field();
    const lm::Field2D<double> wrong_size(2, 3, 10.0);
    CHECK_THROWS_AS(lm::write_exports(dir, z, z, wrong_size, ""), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_exports(dir, z, wrong_size, z, ""), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_exports(dir, lm::Field2D<double>{}, z, z, ""), std::invalid_argument);
    CHECK_FALSE(fs::exists(dir));
}
