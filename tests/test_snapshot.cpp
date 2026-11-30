#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/field2d.hpp"
#include "core/hash.hpp"
#include "core/rng.hpp"
#include "core/snapshot.hpp"
#include "io/snapshot.hpp"
#include "sim/world.hpp"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using lm::Field2D;
using lm::Snapshot;

namespace {

namespace fs = std::filesystem;

fs::path tmp_path(const std::string& name) { return fs::path(LM_TEST_TMP_DIR) / name; }

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_file(const fs::path& path, std::string_view bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    REQUIRE(out);
}

template <typename T>
T get_at(const std::string& bytes, std::size_t pos) {
    T value{};
    REQUIRE(pos + sizeof(T) <= bytes.size());
    std::memcpy(&value, bytes.data() + pos, sizeof(T));
    return value;
}

template <typename T>
void set_at(std::string& bytes, std::size_t pos, T value) {
    REQUIRE(pos + sizeof(T) <= bytes.size());
    std::memcpy(bytes.data() + pos, &value, sizeof(T));
}

// An odd, non-square grid with a non-zero origin and awkward values.
Snapshot sample_snapshot() {
    Snapshot s;
    s.nx = 7;
    s.ny = 5;
    s.dx_m = 33.3;
    s.origin_x_m = 1000.5;
    s.origin_y_m = -250.25;
    s.time_s = 0.1;
    lm::Xoshiro256ss rng(12345);
    for (int k = 0; k < 3; ++k) {
        rng.next();
    }
    s.rng_state = rng.state();
    s.program_version = "test version";
    s.config_text = "# not parsed on load\nkey = \"\xc3\xbe\"\n";

    const auto make = [&s](double base) {
        Field2D<double> f(s.nx, s.ny, s.dx_m, s.origin_x_m, s.origin_y_m);
        double v = base;
        for (double& value : f.values()) {
            value = v;
            v += 1.0 / 3.0;
        }
        return f;
    };
    Field2D<double> bedrock = make(-5.0);
    bedrock(0, 0) = -0.0;
    bedrock(1, 0) = std::numeric_limits<double>::denorm_min();
    bedrock(2, 0) = std::numeric_limits<double>::max();
    bedrock(6, 4) = std::numeric_limits<double>::lowest();
    s.fields = {{"bedrock", bedrock}, {"sediment", make(2.0)}, {"extra", make(100.0)}};
    return s;
}

void check_bit_exact(const Field2D<double>& got, const Field2D<double>& want) {
    REQUIRE(got.nx() == want.nx());
    REQUIRE(got.ny() == want.ny());
    CHECK(got.dx() == want.dx());
    CHECK(got.origin_x() == want.origin_x());
    CHECK(got.origin_y() == want.origin_y());
    for (std::size_t k = 0; k < want.size(); ++k) {
        INFO("value " << k);
        CHECK(std::bit_cast<std::uint64_t>(got.values()[k]) ==
              std::bit_cast<std::uint64_t>(want.values()[k]));
    }
}

// The bytes of a valid file of sample_snapshot().
std::string sample_bytes(const std::string& name) {
    const fs::path path = tmp_path(name);
    lm::write_snapshot(path, sample_snapshot());
    return read_file(path);
}

// Where things are in a version 1 file, worked out from the spec in
// io/snapshot.hpp for sample_snapshot().
struct Layout {
    std::size_t first_entry;  // start of the first table entry
    std::size_t header_crc;   // position of the header CRC
    std::size_t data_start;
};

Layout sample_layout() {
    const Snapshot s = sample_snapshot();
    Layout layout{};
    layout.first_entry = 88 + 4 + s.program_version.size() + 4 + s.config_text.size() + 4;
    std::size_t pos = layout.first_entry;
    for (const auto& field : s.fields) {
        pos += 2 + field.name.size() + 4 + 8 + 8 + 4;
    }
    layout.header_crc = pos;
    layout.data_start = (pos + 4 + 7) / 8 * 8;
    return layout;
}

// Recomputes the header CRC after a deliberate header edit, so that the reader
// gets as far as the check being tested.
void fix_header_crc(std::string& bytes) {
    const std::size_t pos = sample_layout().header_crc;
    set_at(bytes, pos, lm::crc32(std::as_bytes(std::span(bytes.data(), pos))));
}

void check_rejected(const std::string& name, std::string_view bytes, const std::string& message) {
    const fs::path path = tmp_path(name);
    write_file(path, bytes);
    CHECK_THROWS_MATCHES(lm::read_snapshot(path), lm::SnapshotError,
                         MessageMatches(ContainsSubstring(message) &&
                                        ContainsSubstring(path.string())));
}

}  // namespace

TEST_CASE("a snapshot round-trips bit-exactly", "[io][snapshot]") {
    const fs::path path = tmp_path("snapshot_round_trip.lmsnap");
    const Snapshot want = sample_snapshot();
    lm::write_snapshot(path, want);
    const Snapshot got = lm::read_snapshot(path);

    CHECK(got.nx == want.nx);
    CHECK(got.ny == want.ny);
    CHECK(got.dx_m == want.dx_m);
    CHECK(got.origin_x_m == want.origin_x_m);
    CHECK(got.origin_y_m == want.origin_y_m);
    CHECK(std::bit_cast<std::uint64_t>(got.time_s) == std::bit_cast<std::uint64_t>(want.time_s));
    CHECK(got.rng_state == want.rng_state);
    CHECK(got.program_version == want.program_version);
    CHECK(got.config_text == want.config_text);
    REQUIRE(got.fields.size() == want.fields.size());
    for (std::size_t f = 0; f < want.fields.size(); ++f) {
        CHECK(got.fields[f].name == want.fields[f].name);
        check_bit_exact(got.fields[f].data, want.fields[f].data);
    }
}

TEST_CASE("a snapshot with no fields round-trips", "[io][snapshot]") {
    const fs::path path = tmp_path("snapshot_no_fields.lmsnap");
    Snapshot s = sample_snapshot();
    s.fields.clear();
    lm::write_snapshot(path, s);
    CHECK(lm::read_snapshot(path).fields.empty());
}

TEST_CASE("the same snapshot always gives the same bytes", "[io][snapshot]") {
    CHECK(sample_bytes("snapshot_same_a.lmsnap") == sample_bytes("snapshot_same_b.lmsnap"));
}

TEST_CASE("a snapshot file has the documented layout", "[io][snapshot]") {
    const std::string bytes = sample_bytes("snapshot_layout.lmsnap");
    const Layout layout = sample_layout();

    CHECK(bytes.substr(0, 8) == std::string("\x89LMSNAP\n", 8));
    CHECK(bytes.substr(8, 4) == std::string("\x04\x03\x02\x01", 4));
    CHECK(get_at<std::uint32_t>(bytes, 12) == 1);
    CHECK(get_at<std::int32_t>(bytes, 16) == 7);
    CHECK(get_at<std::int32_t>(bytes, 20) == 5);
    CHECK(get_at<double>(bytes, 24) == 33.3);
    CHECK(get_at<double>(bytes, 48) == 0.1);
    CHECK(get_at<std::uint64_t>(bytes, 56) == sample_snapshot().rng_state[0]);

    // First table entry: name length, "bedrock", type, offset, length, CRC.
    const std::size_t entry = layout.first_entry;
    CHECK(get_at<std::uint16_t>(bytes, entry) == 7);
    CHECK(bytes.substr(entry + 2, 7) == "bedrock");
    CHECK(get_at<std::uint32_t>(bytes, entry + 9) == 1);
    CHECK(get_at<std::uint64_t>(bytes, entry + 13) == layout.data_start);
    CHECK(get_at<std::uint64_t>(bytes, entry + 21) == 7 * 5 * 8);

    CHECK(layout.data_start % 8 == 0);
    CHECK(bytes.size() == layout.data_start + 3 * 7 * 5 * 8);
    CHECK(get_at<std::uint32_t>(bytes, layout.header_crc) ==
          lm::crc32(std::as_bytes(std::span(bytes.data(), layout.header_crc))));
    // Cell (2, 0) is the third value of the first field.
    CHECK(get_at<double>(bytes, layout.data_start + 2 * 8) == std::numeric_limits<double>::max());
}

TEST_CASE("a wrong magic word is reported", "[io][snapshot]") {
    std::string bytes = sample_bytes("snapshot_magic_src.lmsnap");
    bytes[1] = 'X';
    check_rejected("snapshot_magic.lmsnap", bytes, "wrong magic word");
    check_rejected("snapshot_text.lmsnap", "this is just a text file, nothing more",
                   "wrong magic word");
}

TEST_CASE("a newer format version is reported, whatever else the file holds", "[io][snapshot]") {
    std::string bytes = sample_bytes("snapshot_version_src.lmsnap");
    set_at<std::uint32_t>(bytes, 12, 2);
    // The header CRC is now wrong too; the version must win.
    check_rejected("snapshot_version.lmsnap", bytes,
                   "format version 2 is newer than this program supports (1)");
    check_rejected("snapshot_version_short.lmsnap", bytes.substr(0, 16), "newer");

    set_at<std::uint32_t>(bytes, 12, 0);
    check_rejected("snapshot_version_zero.lmsnap", bytes, "invalid format version 0");
}

TEST_CASE("a big-endian or damaged endian marker is reported", "[io][snapshot]") {
    std::string bytes = sample_bytes("snapshot_endian_src.lmsnap");
    bytes.replace(8, 4, std::string("\x01\x02\x03\x04", 4));
    check_rejected("snapshot_big_endian.lmsnap", bytes, "big-endian");
    bytes[8] = '\x7f';
    check_rejected("snapshot_bad_endian.lmsnap", bytes, "bad endian marker");
}

TEST_CASE("a file truncated anywhere is rejected", "[io][snapshot]") {
    const std::string bytes = sample_bytes("snapshot_truncate_src.lmsnap");
    const fs::path path = tmp_path("snapshot_truncated.lmsnap");
    for (std::size_t length = 0; length < bytes.size(); ++length) {
        INFO("length " << length);
        write_file(path, std::string_view(bytes).substr(0, length));
        CHECK_THROWS_AS(lm::read_snapshot(path), lm::SnapshotError);
    }
    check_rejected("snapshot_truncated_data.lmsnap", bytes.substr(0, bytes.size() - 1),
                   "field 'extra': file is truncated");
}

TEST_CASE("flipping any single byte is detected", "[io][snapshot]") {
    const std::string bytes = sample_bytes("snapshot_flip_src.lmsnap");
    const fs::path path = tmp_path("snapshot_flipped.lmsnap");
    for (std::size_t pos = 0; pos < bytes.size(); ++pos) {
        INFO("byte " << pos);
        std::string damaged = bytes;
        damaged[pos] = static_cast<char>(damaged[pos] ^ 0x10);
        write_file(path, damaged);
        CHECK_THROWS_AS(lm::read_snapshot(path), lm::SnapshotError);
    }
}

TEST_CASE("checksum mismatches say what is damaged", "[io][snapshot]") {
    const std::string bytes = sample_bytes("snapshot_checksum_src.lmsnap");
    const Layout layout = sample_layout();

    std::string data = bytes;
    data[layout.data_start + 7 * 5 * 8 + 3] ^= 1;  // inside the second field
    check_rejected("snapshot_data_damage.lmsnap", data, "field 'sediment': checksum mismatch");

    std::string header = bytes;
    header[48] ^= 1;  // time_s
    check_rejected("snapshot_header_damage.lmsnap", header, "header checksum mismatch");
}

TEST_CASE("bytes after the last field are rejected", "[io][snapshot]") {
    const std::string bytes = sample_bytes("snapshot_trailing_src.lmsnap") + "x";
    check_rejected("snapshot_trailing.lmsnap", bytes, "1 unexpected bytes");
}

TEST_CASE("invalid header values are rejected even with a correct CRC", "[io][snapshot]") {
    const std::string valid = sample_bytes("snapshot_values_src.lmsnap");
    const Layout layout = sample_layout();

    std::string bytes = valid;
    for (std::size_t word = 0; word < 4; ++word) {
        set_at<std::uint64_t>(bytes, 56 + 8 * word, 0);
    }
    fix_header_crc(bytes);
    check_rejected("snapshot_zero_rng.lmsnap", bytes, "random generator state is all zero");

    bytes = valid;
    set_at<std::int32_t>(bytes, 16, -7);
    fix_header_crc(bytes);
    check_rejected("snapshot_bad_nx.lmsnap", bytes, "outside 1..65536");

    // A grid far larger than the file must fail before anything is allocated.
    bytes = valid;
    set_at<std::int32_t>(bytes, 16, 65536);
    set_at<std::int32_t>(bytes, 20, 65536);
    fix_header_crc(bytes);
    check_rejected("snapshot_huge_grid.lmsnap", bytes, "does not match the grid");

    bytes = valid;
    set_at<std::uint32_t>(bytes, layout.first_entry + 9, 2);
    fix_header_crc(bytes);
    check_rejected("snapshot_bad_type.lmsnap", bytes, "field 'bedrock': unknown type code 2");

    bytes = valid;
    set_at<std::uint64_t>(bytes, layout.first_entry + 13, ~std::uint64_t{0} - 7);
    fix_header_crc(bytes);
    check_rejected("snapshot_bad_offset.lmsnap", bytes, "field 'bedrock': data offset");

    bytes = valid;
    set_at<std::uint64_t>(bytes, layout.first_entry + 21, ~std::uint64_t{0});
    fix_header_crc(bytes);
    check_rejected("snapshot_bad_length.lmsnap", bytes, "field 'bedrock': data length");
}

TEST_CASE("duplicate field names in a file are rejected", "[io][snapshot]") {
    // Write two names of equal length, then make them equal.
    const fs::path path = tmp_path("snapshot_duplicate_src.lmsnap");
    Snapshot s = sample_snapshot();
    s.fields[1].name = "bedrocX";
    lm::write_snapshot(path, s);
    std::string bytes = read_file(path);
    const std::size_t pos = bytes.find("bedrocX");
    REQUIRE(pos != std::string::npos);
    bytes[pos + 6] = 'k';
    // "bedrocX" is one byte shorter than "sediment".
    const std::size_t crc_pos = sample_layout().header_crc - 1;
    set_at(bytes, crc_pos, lm::crc32(std::as_bytes(std::span(bytes.data(), crc_pos))));
    check_rejected("snapshot_duplicate.lmsnap", bytes, "duplicate field name 'bedrock'");
}

TEST_CASE("a missing file and a directory are reported", "[io][snapshot]") {
    CHECK_THROWS_AS(lm::read_snapshot(tmp_path("snapshot_does_not_exist.lmsnap")),
                    lm::SnapshotError);
    CHECK_THROWS_AS(lm::read_snapshot(fs::path(LM_TEST_TMP_DIR)), lm::SnapshotError);
}

TEST_CASE("write_snapshot refuses what read_snapshot would reject", "[io][snapshot]") {
    const fs::path path = tmp_path("snapshot_refused.lmsnap");
    fs::remove(path);
    const auto refused = [&path](const Snapshot& s) {
        CHECK_THROWS_AS(lm::write_snapshot(path, s), lm::SnapshotError);
        CHECK_FALSE(fs::exists(path));
    };

    Snapshot s = sample_snapshot();
    s.fields[1].name = "bedrock";
    refused(s);

    s = sample_snapshot();
    s.fields[0].name = "";
    refused(s);

    s = sample_snapshot();
    s.fields[0].name = std::string(256, 'a');
    refused(s);

    s = sample_snapshot();
    s.fields[2].data = Field2D<double>(5, 7, s.dx_m, s.origin_x_m, s.origin_y_m);
    refused(s);

    s = sample_snapshot();
    s.dx_m = 34.0;  // the fields keep 33.3
    refused(s);

    s = sample_snapshot();
    s.rng_state = {};
    refused(s);

    s = sample_snapshot();
    s.time_s = std::numeric_limits<double>::infinity();
    refused(s);
}

// --- World ------------------------------------------------------------------

namespace {

lm::Config small_config() {
    lm::Config config;
    config.map = {.width_m = 12800.0, .nx = 64, .ny = 48};
    config.terrain = {.seed = 7,
                      .base_wavelength_m = 6400.0,
                      .relief_m = 800.0,
                      .octaves = 5,
                      .lacunarity = 2.0,
                      .gain = 0.5};
    return config;
}

}  // namespace

TEST_CASE("the world's random stream follows its frozen definition", "[sim][world]") {
    // Computed by a separate Python version written from sim/world.hpp.
    const lm::Xoshiro256ss::State expected = {0xe72dad3c9ce72e47ULL, 0xa452a4114eff9f2fULL,
                                              0x8e459f3deeb9195aULL, 0x9975db637a52d973ULL};
    CHECK(lm::make_world_rng(7).state() == expected);
    CHECK(lm::generate_world(small_config()).rng.state() == expected);
    // Not the plain seeding, whose state is the terrain's first SplitMix64
    // draws.
    CHECK(lm::make_world_rng(7).state() != lm::Xoshiro256ss(7).state());
}

TEST_CASE("a world survives saving and loading", "[sim][world][snapshot]") {
    lm::World world = lm::generate_world(small_config());
    world.time_s = 0.1;
    world.rng.next();
    for (double& value : world.sediment.values()) {
        value = 0.25;
    }

    const fs::path path = tmp_path("snapshot_world.lmsnap");
    lm::write_snapshot(path, lm::to_snapshot(world, "config record"));
    Snapshot snapshot = lm::read_snapshot(path);
    CHECK(snapshot.config_text == "config record");
    CHECK(snapshot.program_version.starts_with("landmotun "));
    // A field the loader does not know is ignored.
    snapshot.fields.push_back({"unknown", world.bedrock});

    lm::World loaded = lm::world_from_snapshot(snapshot);
    CHECK(lm::hash_field(loaded.bedrock) == lm::hash_field(world.bedrock));
    CHECK(lm::hash_field(loaded.sediment) == lm::hash_field(world.sediment));
    CHECK(loaded.bedrock.dx() == world.bedrock.dx());
    CHECK(loaded.time_s == world.time_s);
    CHECK(loaded.rng.state() == world.rng.state());
    CHECK(loaded.rng.next() == world.rng.next());
}

TEST_CASE("loading a world needs both terrain layers", "[sim][world]") {
    const lm::World world = lm::generate_world(small_config());
    for (const std::size_t missing : {std::size_t{0}, std::size_t{1}}) {
        Snapshot s = lm::to_snapshot(world, "");
        const std::string name = s.fields[missing].name;
        s.fields.erase(s.fields.begin() + static_cast<std::ptrdiff_t>(missing));
        CHECK_THROWS_MATCHES(lm::world_from_snapshot(s), std::invalid_argument,
                             MessageMatches(ContainsSubstring("no field '" + name + "'")));
    }
}

TEST_CASE("worlds with mismatched grids are refused", "[sim][world]") {
    lm::World world = lm::generate_world(small_config());
    Snapshot s = lm::to_snapshot(world, "");
    s.dx_m *= 2.0;
    CHECK_THROWS_AS(lm::world_from_snapshot(s), std::invalid_argument);

    world.sediment = Field2D<double>(2, 2, 1.0);
    CHECK_THROWS_AS(lm::to_snapshot(world, ""), std::invalid_argument);
}
