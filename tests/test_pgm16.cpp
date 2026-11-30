#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "io/pgm16.hpp"
#include "io/toml_write.hpp"

using lm::Field2D;

namespace {

namespace fs = std::filesystem;

fs::path tmp_path(const std::string& name) { return fs::path(LM_TEST_TMP_DIR) / name; }

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// 3 x 2 field, codes in field order:
//   j=1 (north): 0x0102 0x0304 0xFFFF
//   j=0 (south): 0x0000 0x00FF 0xFF00
Field2D<std::uint16_t> sample_codes() {
    Field2D<std::uint16_t> f(3, 2, 25.0, 1000.0, -500.0);
    f(0, 0) = 0x0000;
    f(1, 0) = 0x00FF;
    f(2, 0) = 0xFF00;
    f(0, 1) = 0x0102;
    f(1, 1) = 0x0304;
    f(2, 1) = 0xFFFF;
    return f;
}

}  // namespace

TEST_CASE("write_pgm16 writes the exact Netpbm bytes, north-up and big-endian", "[io][pgm16]") {
    const fs::path path = tmp_path("pgm16_exact_bytes.pgm");
    lm::write_pgm16(path, sample_codes(), 1.0, 0.0);

    const std::string expected_header = "P5\n3 2\n65535\n";
    // Top image row is j = 1, then j = 0; each sample high byte first.
    const unsigned char expected_data[] = {
        0x01, 0x02, 0x03, 0x04, 0xFF, 0xFF,  // j = 1
        0x00, 0x00, 0x00, 0xFF, 0xFF, 0x00,  // j = 0
    };
    std::string expected = expected_header;
    expected.append(reinterpret_cast<const char*>(expected_data), sizeof expected_data);

    CHECK(read_file(path) == expected);
}

TEST_CASE("write_pgm16 writes a sidecar with scale, offset and geometry", "[io][pgm16]") {
    const fs::path path = tmp_path("pgm16_sidecar.pgm");
    lm::write_pgm16(path, sample_codes(), 0.5, -12.25);

    CHECK(lm::pgm16_sidecar_path(path) == tmp_path("pgm16_sidecar.toml"));
    const std::string toml = read_file(tmp_path("pgm16_sidecar.toml"));

    // Everything after the comment lines, which contain the program version.
    const std::string table =
        "[pgm16]\n"
        "file = \"pgm16_sidecar.pgm\"\n"
        "nx = 3\n"
        "ny = 2\n"
        "scale = 0.5\n"
        "offset = -12.25\n"
        "dx_m = 25.0\n"
        "origin_x_m = 1000.0\n"
        "origin_y_m = -500.0\n"
        "row_order = \"north_up\"\n";
    REQUIRE(toml.size() >= table.size());
    CHECK(toml.substr(toml.size() - table.size()) == table);
    CHECK(toml.starts_with("# Sidecar for pgm16_sidecar.pgm, written by landmotun "));
}

TEST_CASE("Sidecar floats in exponent form get no .0 suffix", "[io][pgm16]") {
    const fs::path path = tmp_path("pgm16_exponent.pgm");
    lm::write_pgm16(path, sample_codes(), 1e-05, 1e+20);
    const std::string toml = read_file(tmp_path("pgm16_exponent.toml"));
    CHECK(toml.find("\nscale = 1e-05\n") != std::string::npos);
    CHECK(toml.find("\noffset = 1e+20\n") != std::string::npos);
}

TEST_CASE("toml_float gives round-trip TOML floats", "[io][pgm16]") {
    CHECK(lm::toml_float(1.0) == "1.0");
    CHECK(lm::toml_float(0.0) == "0.0");
    CHECK(lm::toml_float(-0.0) == "-0.0");
    CHECK(lm::toml_float(-3.0) == "-3.0");
    CHECK(lm::toml_float(0.1) == "0.1");
    CHECK(lm::toml_float(1e-05) == "1e-05");
    CHECK(lm::toml_float(1e+20) == "1e+20");
    CHECK(lm::toml_float(123456789.0) == "123456789.0");
    CHECK(lm::toml_float(0.30000000000000004) == "0.30000000000000004");
    CHECK_THROWS_AS(lm::toml_float(std::numeric_limits<double>::infinity()),
                    std::invalid_argument);
    CHECK_THROWS_AS(lm::toml_float(std::numeric_limits<double>::quiet_NaN()),
                    std::invalid_argument);
}

TEST_CASE("write_pgm16 rejects bad scale and offset", "[io][pgm16]") {
    const fs::path path = tmp_path("pgm16_bad_args.pgm");
    const auto codes = sample_codes();
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_AS(lm::write_pgm16(path, codes, 0.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_pgm16(path, codes, nan, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_pgm16(path, codes, inf, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_pgm16(path, codes, 1.0, nan), std::invalid_argument);
    CHECK_THROWS_AS(lm::write_pgm16(path, Field2D<std::uint16_t>{}, 1.0, 0.0),
                    std::invalid_argument);
}

TEST_CASE("write_pgm16 throws when the folder does not exist", "[io][pgm16]") {
    const fs::path path = tmp_path("no_such_folder/pgm16.pgm");
    CHECK_THROWS_AS(lm::write_pgm16(path, sample_codes(), 1.0, 0.0), std::runtime_error);
}
