#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "io/png.hpp"

namespace {

namespace fs = std::filesystem;

fs::path tmp_path(const std::string& name) { return fs::path(LM_TEST_TMP_DIR) / name; }

std::vector<std::uint8_t> read_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::uint32_t be32(const std::vector<std::uint8_t>& b, std::size_t at) {
    return (std::uint32_t{b[at]} << 24) | (std::uint32_t{b[at + 1]} << 16) |
           (std::uint32_t{b[at + 2]} << 8) | std::uint32_t{b[at + 3]};
}

}  // namespace

TEST_CASE("write_png8 writes a PNG with the right header", "[io][png]") {
    const fs::path path = tmp_path("png_header.png");
    const int w = 5;
    const int h = 3;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(w * h * 3));
    for (std::size_t k = 0; k < pixels.size(); ++k) {
        pixels[k] = static_cast<std::uint8_t>(k * 7);
    }
    lm::write_png8(path, w, h, 3, pixels);

    const auto png = read_bytes(path);
    REQUIRE(png.size() > 33);

    // 8-byte PNG signature.
    const std::vector<std::uint8_t> signature = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    CHECK(std::vector<std::uint8_t>(png.begin(), png.begin() + 8) == signature);

    // First chunk is IHDR: length 13, then width, height, bit depth, colour type.
    CHECK(be32(png, 8) == 13);
    CHECK(std::string(png.begin() + 12, png.begin() + 16) == "IHDR");
    CHECK(be32(png, 16) == 5);
    CHECK(be32(png, 20) == 3);
    CHECK(png[24] == 8);  // bits per channel
    CHECK(png[25] == 2);  // colour type 2 = RGB
}

TEST_CASE("write_png8 rejects bad arguments", "[io][png]") {
    const fs::path path = tmp_path("png_bad_args.png");
    const std::vector<std::uint8_t> four(4);

    CHECK_THROWS_AS(lm::write_png8(path, 0, 4, 1, four), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_png8(path, 4, -1, 1, four), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_png8(path, 2, 2, 0, four), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_png8(path, 1, 1, 5, four), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_png8(path, 2, 2, 3, four), std::invalid_argument);  // needs 12
    CHECK_THROWS_AS(lm::write_png8(path, 65536, 65536, 4, four), std::invalid_argument);
    CHECK_NOTHROW(lm::write_png8(path, 2, 2, 1, four));
}

TEST_CASE("write_png8 throws when the folder does not exist", "[io][png]") {
    const std::vector<std::uint8_t> one(1);
    CHECK_THROWS_AS(lm::write_png8(tmp_path("no_such_folder/x.png"), 1, 1, 1, one),
                    std::runtime_error);
}
