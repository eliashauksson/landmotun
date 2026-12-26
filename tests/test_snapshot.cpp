#include <algorithm>
#include <bit>
#include <cmath>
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
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/field2d.hpp"
#include "core/hash.hpp"
#include "core/rng.hpp"
#include "core/snapshot.hpp"
#include "io/snapshot.hpp"
#include "same_world.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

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

    s.scalars = {{"first", -0.0}, {"second", 1.0 / 3.0}};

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

// Where things are in a version 2 file, worked out from the spec in
// io/snapshot.hpp for sample_snapshot().
struct Layout {
    std::size_t scalar_count;  // position of the scalar count
    std::size_t first_scalar;  // start of the first scalar entry
    std::size_t first_entry;   // start of the first field table entry
    std::size_t header_crc;   // position of the header CRC
    std::size_t data_start;
};

Layout sample_layout() {
    const Snapshot s = sample_snapshot();
    Layout layout{};
    layout.scalar_count = 88 + 4 + s.program_version.size() + 4 + s.config_text.size();
    layout.first_scalar = layout.scalar_count + 4;
    std::size_t pos = layout.first_scalar;
    for (const auto& scalar : s.scalars) {
        pos += 2 + scalar.name.size() + 8;
    }
    layout.first_entry = pos + 4;
    pos = layout.first_entry;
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
    CHECK(got.format_version == 2);
    REQUIRE(got.scalars.size() == want.scalars.size());
    for (std::size_t n = 0; n < want.scalars.size(); ++n) {
        CHECK(got.scalars[n].name == want.scalars[n].name);
        CHECK(std::bit_cast<std::uint64_t>(got.scalars[n].value) ==
              std::bit_cast<std::uint64_t>(want.scalars[n].value));
    }
    REQUIRE(got.fields.size() == want.fields.size());
    for (std::size_t f = 0; f < want.fields.size(); ++f) {
        CHECK(got.fields[f].name == want.fields[f].name);
        check_bit_exact(got.fields[f].data, want.fields[f].data);
    }
}

TEST_CASE("a snapshot with no fields or scalars round-trips", "[io][snapshot]") {
    const fs::path path = tmp_path("snapshot_no_fields.lmsnap");
    Snapshot s = sample_snapshot();
    s.fields.clear();
    s.scalars.clear();
    lm::write_snapshot(path, s);
    CHECK(lm::read_snapshot(path).fields.empty());
    CHECK(lm::read_snapshot(path).scalars.empty());
}

TEST_CASE("the same snapshot always gives the same bytes", "[io][snapshot]") {
    CHECK(sample_bytes("snapshot_same_a.lmsnap") == sample_bytes("snapshot_same_b.lmsnap"));
}

TEST_CASE("a snapshot file has the documented layout", "[io][snapshot]") {
    const std::string bytes = sample_bytes("snapshot_layout.lmsnap");
    const Layout layout = sample_layout();

    CHECK(bytes.substr(0, 8) == std::string("\x89LMSNAP\n", 8));
    CHECK(bytes.substr(8, 4) == std::string("\x04\x03\x02\x01", 4));
    CHECK(get_at<std::uint32_t>(bytes, 12) == 2);
    CHECK(get_at<std::int32_t>(bytes, 16) == 7);
    CHECK(get_at<std::int32_t>(bytes, 20) == 5);
    CHECK(get_at<double>(bytes, 24) == 33.3);
    CHECK(get_at<double>(bytes, 48) == 0.1);
    CHECK(get_at<std::uint64_t>(bytes, 56) == sample_snapshot().rng_state[0]);

    // The scalar table: the count, then name length, name and value.
    CHECK(get_at<std::uint32_t>(bytes, layout.scalar_count) == 2);
    CHECK(get_at<std::uint16_t>(bytes, layout.first_scalar) == 5);
    CHECK(bytes.substr(layout.first_scalar + 2, 5) == "first");
    CHECK(std::signbit(get_at<double>(bytes, layout.first_scalar + 7)));
    CHECK(get_at<std::uint16_t>(bytes, layout.first_scalar + 15) == 6);
    CHECK(bytes.substr(layout.first_scalar + 17, 6) == "second");
    CHECK(get_at<double>(bytes, layout.first_scalar + 23) == 1.0 / 3.0);
    CHECK(get_at<std::uint32_t>(bytes, layout.first_entry - 4) == 3);

    // First field table entry: name length, "bedrock", type, offset, length, CRC.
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
    set_at<std::uint32_t>(bytes, 12, 4);
    // The header CRC is now wrong too; the version must win.
    check_rejected("snapshot_version.lmsnap", bytes,
                   "format version 4 is newer than this program supports (3)");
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

namespace {

template <typename T>
void append(std::string& out, T value) {
    char bytes[sizeof(T)];
    std::memcpy(bytes, &value, sizeof(T));
    out.append(bytes, sizeof(T));
}

// A version 1 file with one field, put together from the spec, since the
// program no longer writes that version.
std::string version_1_bytes(const Snapshot& s) {
    const lm::NamedField& field = s.fields.at(0);
    const auto data = std::as_bytes(field.data.values());
    std::string out("\x89LMSNAP\n", 8);
    append<std::uint32_t>(out, 0x01020304u);
    append<std::uint32_t>(out, 1);
    append<std::int32_t>(out, s.nx);
    append<std::int32_t>(out, s.ny);
    append(out, s.dx_m);
    append(out, s.origin_x_m);
    append(out, s.origin_y_m);
    append(out, s.time_s);
    for (const std::uint64_t word : s.rng_state) {
        append(out, word);
    }
    for (const std::string& text : {s.program_version, s.config_text}) {
        append(out, static_cast<std::uint32_t>(text.size()));
        out += text;
    }
    append<std::uint32_t>(out, 1);  // field count: no scalar table before it
    append(out, static_cast<std::uint16_t>(field.name.size()));
    out += field.name;
    append<std::uint32_t>(out, 1);  // f64
    const std::size_t header_size = out.size() + 8 + 8 + 4 + 4;
    const std::size_t data_start = (header_size + 7) / 8 * 8;
    append<std::uint64_t>(out, data_start);
    append<std::uint64_t>(out, data.size());
    append(out, lm::crc32(data));
    append(out, lm::crc32(std::as_bytes(std::span(out))));
    out.resize(data_start, '\0');
    out.append(reinterpret_cast<const char*>(data.data()), data.size());
    return out;
}

}  // namespace

TEST_CASE("a version 1 file is still read", "[io][snapshot]") {
    const Snapshot want = sample_snapshot();
    const fs::path path = tmp_path("snapshot_version_1.lmsnap");
    write_file(path, version_1_bytes(want));
    const Snapshot got = lm::read_snapshot(path);
    CHECK(got.format_version == 1);
    CHECK(got.nx == want.nx);
    CHECK(got.ny == want.ny);
    CHECK(got.time_s == want.time_s);
    CHECK(got.rng_state == want.rng_state);
    CHECK(got.config_text == want.config_text);
    CHECK(got.scalars.empty());
    REQUIRE(got.fields.size() == 1);
    CHECK(got.fields[0].name == "bedrock");
    check_bit_exact(got.fields[0].data, want.fields[0].data);
}

TEST_CASE("the head alone gives the grid and the time", "[io][snapshot]") {
    Snapshot want;
    want.nx = 5;
    want.ny = 3;
    want.dx_m = 100.0;
    want.time_s = 1234.5 * 365.25 * 86400.0;
    want.rng_state = {1, 2, 3, 4};
    want.fields = {{"bedrock", Field2D<double>(5, 3, 100.0)}};
    const fs::path path = tmp_path("snapshot_head.lmsnap");
    lm::write_snapshot(path, want);
    const std::string valid = read_file(path);
    const auto check_head = [&path] {
        const lm::SnapshotHead head = lm::read_snapshot_head(path);
        const Snapshot whole = lm::read_snapshot(path);
        CHECK(head.nx == 5);
        CHECK(head.ny == 3);
        CHECK(head.nx == whole.nx);
        CHECK(head.ny == whole.ny);
        CHECK(head.dx_m == whole.dx_m);
        CHECK(head.time_s == whole.time_s);
    };
    check_head();
    write_file(path, version_1_bytes(want));
    check_head();
    // What follows is not looked at.
    write_file(path, valid.substr(0, 56));
    CHECK(lm::read_snapshot_head(path).time_s == want.time_s);

    const auto check_refused = [&path](std::string_view bytes, const std::string& message) {
        write_file(path, bytes);
        CHECK_THROWS_MATCHES(lm::read_snapshot_head(path), lm::SnapshotError,
                             MessageMatches(ContainsSubstring(message)));
    };
    check_refused(valid.substr(0, 55), "truncated");
    check_refused("no snapshot, but a text that is longer than the head's 56 bytes",
                  "wrong magic word");
    std::string bytes = valid;
    set_at<std::uint32_t>(bytes, 12, 4);
    check_refused(bytes, "format version 4 is newer");
    bytes = valid;
    set_at<std::int32_t>(bytes, 16, 0);
    check_refused(bytes, "grid size 0 x 3");
}

TEST_CASE("invalid scalars in a file are rejected even with a correct CRC", "[io][snapshot]") {
    const std::string valid = sample_bytes("snapshot_scalar_src.lmsnap");
    const Layout layout = sample_layout();
    // The second scalar: its name is 17 bytes after the first entry.
    const std::size_t second_name = layout.first_scalar + 17;

    std::string bytes = valid;
    set_at(bytes, layout.first_scalar + 7, std::numeric_limits<double>::quiet_NaN());
    fix_header_crc(bytes);
    check_rejected("snapshot_scalar_nan.lmsnap", bytes, "scalar 'first' is not finite");

    bytes = valid;
    set_at(bytes, layout.first_scalar + 7, -std::numeric_limits<double>::infinity());
    fix_header_crc(bytes);
    check_rejected("snapshot_scalar_inf.lmsnap", bytes, "scalar 'first' is not finite");

    bytes = valid;
    set_at<std::uint32_t>(bytes, layout.scalar_count, 1025);
    check_rejected("snapshot_scalar_count.lmsnap", bytes, "scalar count 1025 is above 1024");

    // Two names of five bytes, then made equal.
    Snapshot s = sample_snapshot();
    s.scalars[1].name = "firsX";
    const fs::path path = tmp_path("snapshot_scalar_duplicate_src.lmsnap");
    lm::write_snapshot(path, s);
    bytes = read_file(path);
    REQUIRE(bytes.substr(second_name, 5) == "firsX");
    bytes[second_name + 4] = 't';
    const std::size_t crc_pos = layout.header_crc - 1;  // one byte shorter than "second"
    set_at(bytes, crc_pos, lm::crc32(std::as_bytes(std::span(bytes.data(), crc_pos))));
    check_rejected("snapshot_scalar_duplicate.lmsnap", bytes, "duplicate scalar name 'first'");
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

    s = sample_snapshot();
    s.scalars[1].name = "first";
    refused(s);

    s = sample_snapshot();
    s.scalars[0].name = "";
    refused(s);

    s = sample_snapshot();
    s.scalars[0].name = std::string(256, 'a');
    refused(s);

    s = sample_snapshot();
    s.scalars[0].value = std::numeric_limits<double>::quiet_NaN();
    refused(s);

    s = sample_snapshot();
    s.scalars.assign(1025, {"x", 0.0});
    for (std::size_t n = 0; n < s.scalars.size(); ++n) {
        s.scalars[n].name += std::to_string(n);
    }
    refused(s);
}

// --- World ------------------------------------------------------------------

namespace {

lm::Config small_config() {
    lm::Config config;
    config.map = {.width_m = 12800.0, .nx = 64, .ny = 48};
    config.uplift.rate_m_per_yr = 0.002;
    config.climate.rain_m_per_yr = 0.75;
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
    // As a new world of this config, then changed, as by commands.
    CHECK(world.forcing == lm::Forcing{0.002, 0.75});
    world.forcing = {0.25, 0.5};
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

    // A fallback that differs, to show it is not used.
    lm::LoadedWorld result = lm::world_from_snapshot(snapshot, {9.0, 9.0});
    CHECK_FALSE(result.forcing_from_fallback);
    lm::World& loaded = result.world;
    CHECK(loaded.forcing == lm::Forcing{0.25, 0.5});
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
        CHECK_THROWS_MATCHES(lm::world_from_snapshot(s, {}), std::invalid_argument,
                             MessageMatches(ContainsSubstring("no field '" + name + "'")));
    }
}

TEST_CASE("a snapshot without forcing gets the fallback, and says so", "[sim][world]") {
    Snapshot s = lm::to_snapshot(lm::generate_world(small_config()), "");
    s.scalars.clear();  // as every version 1 file
    const lm::LoadedWorld loaded = lm::world_from_snapshot(s, {0.125, 2.0});
    CHECK(loaded.forcing_from_fallback);
    CHECK(loaded.world.forcing == lm::Forcing{0.125, 2.0});
    CHECK_THROWS_AS(lm::world_from_snapshot(s, {-1.0, 2.0}), std::invalid_argument);
}

TEST_CASE("half a forcing or a bad one is refused", "[sim][world]") {
    const lm::World world = lm::generate_world(small_config());
    for (const std::size_t missing : {std::size_t{0}, std::size_t{1}}) {
        Snapshot s = lm::to_snapshot(world, "");
        const std::string name = s.scalars.at(missing).name;
        s.scalars.erase(s.scalars.begin() + static_cast<std::ptrdiff_t>(missing));
        CHECK_THROWS_MATCHES(lm::world_from_snapshot(s, {}), std::invalid_argument,
                             MessageMatches(ContainsSubstring("no scalar '" + name + "'")));
    }

    Snapshot s = lm::to_snapshot(world, "");
    s.scalars.at(1).value = -0.5;
    CHECK_THROWS_MATCHES(lm::world_from_snapshot(s, {}), std::invalid_argument,
                         MessageMatches(ContainsSubstring("rain_m_per_yr must be")));
    // A bad fallback does not matter when the snapshot has its own forcing.
    CHECK_NOTHROW(lm::world_from_snapshot(lm::to_snapshot(world, ""), {-1.0, -1.0}));

    lm::World bad = world;
    bad.forcing.uplift_m_per_yr = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_AS(lm::to_snapshot(bad, ""), std::invalid_argument);
}

TEST_CASE("a world's seed survives a snapshot", "[sim][world]") {
    lm::Config config = small_config();
    // Both halves in use, and the largest seed a config takes.
    for (const std::uint64_t seed :
         {std::uint64_t{0}, std::uint64_t{7}, std::uint64_t{0x12345678'9abcdef0},
          (std::uint64_t{1} << 63) - 1}) {
        config.terrain.seed = seed;
        const lm::World world = lm::generate_world(config);
        CHECK(world.seed == seed);
        const fs::path path = tmp_path("snapshot_seed.lmsnap");
        lm::write_snapshot(path, lm::to_snapshot(world, ""));
        const lm::LoadedWorld loaded = lm::world_from_snapshot(lm::read_snapshot(path), {});
        CHECK(loaded.world.seed == seed);
        CHECK_FALSE(loaded.seed_from_fallback);
    }
    lm::World bad = lm::generate_world(config);
    bad.seed = std::uint64_t{1} << 63;
    CHECK_THROWS_AS(lm::to_snapshot(bad, ""), std::invalid_argument);
}

TEST_CASE("a snapshot without a seed gets 0 and says so; a broken one is refused",
          "[sim][world]") {
    const Snapshot whole = lm::to_snapshot(lm::generate_world(small_config()), "");
    const auto without = [&whole](const std::string& name) {
        Snapshot s = whole;
        std::erase_if(s.scalars, [&](const lm::NamedScalar& scalar) { return scalar.name == name; });
        REQUIRE(s.scalars.size() + 1 == whole.scalars.size());
        return s;
    };
    Snapshot none = without(lm::seed_low_name);
    std::erase_if(none.scalars, [](const lm::NamedScalar& scalar) {
        return scalar.name == lm::seed_high_name;
    });
    const lm::LoadedWorld loaded = lm::world_from_snapshot(none, {});
    CHECK(loaded.world.seed == 0);
    CHECK(loaded.seed_from_fallback);

    for (const std::string name : {lm::seed_low_name, lm::seed_high_name}) {
        CHECK_THROWS_MATCHES(lm::world_from_snapshot(without(name), {}), std::invalid_argument,
                             MessageMatches(ContainsSubstring("no scalar '" + name + "'")));
        for (const double value : {0.5, -1.0, 0x1p32}) {
            Snapshot s = without(name);
            s.scalars.push_back({name, value});
            CHECK_THROWS_MATCHES(lm::world_from_snapshot(s, {}), std::invalid_argument,
                                 MessageMatches(ContainsSubstring("'" + name + "' is not a")));
        }
    }
    Snapshot s = without(lm::seed_high_name);
    s.scalars.push_back({lm::seed_high_name, 0x1p31});  // a seed of 2^63
    CHECK_THROWS_AS(lm::world_from_snapshot(s, {}), std::invalid_argument);
}

TEST_CASE("worlds with mismatched grids are refused", "[sim][world]") {
    lm::World world = lm::generate_world(small_config());
    Snapshot s = lm::to_snapshot(world, "");
    s.dx_m *= 2.0;
    CHECK_THROWS_AS(lm::world_from_snapshot(s, {}), std::invalid_argument);

    world.sediment = Field2D<double>(2, 2, 1.0);
    CHECK_THROWS_AS(lm::to_snapshot(world, ""), std::invalid_argument);
}

namespace {

const std::vector<std::string> sea_names = {"sea_fall_m", "sea_fall_yr", "sea_rise_yr",
                                            "sea_high_yr"};

// The world of small_config with a sea that moves, half way down its fall.
lm::World moving_sea_world() {
    lm::Config config = small_config();
    config.sea = {120.0, 80'000.0, 10'000.0, 5'000.0};
    lm::World world = lm::generate_world(config);
    world.time_s = 40'000.0 * year;
    return world;
}

// The snapshot with this value for one of its scalars.
Snapshot with_scalar(Snapshot s, const std::string& name, double value) {
    std::size_t found = 0;
    for (lm::NamedScalar& scalar : s.scalars) {
        if (scalar.name == name) {
            scalar.value = value;
            ++found;
        }
    }
    REQUIRE(found == 1);
    return s;
}

}  // namespace

TEST_CASE("only a world whose sea moves is saved as version 3", "[sim][world][snapshot]") {
    const lm::World fixed = lm::generate_world(small_config());
    const lm::World moving = moving_sea_world();
    const Snapshot of_fixed = lm::to_snapshot(fixed, "");
    const Snapshot of_moving = lm::to_snapshot(moving, "");
    CHECK(of_fixed.least_version == 2);
    CHECK(of_moving.least_version == 3);

    // The forcing and the seed, as before; then the curve, if there is one.
    REQUIRE(of_fixed.scalars.size() == 4);
    for (const char* name : {lm::uplift_scalar_name, lm::rain_scalar_name, lm::seed_low_name,
                             lm::seed_high_name}) {
        CHECK(of_fixed.find_scalar(name) != nullptr);
    }
    REQUIRE(of_moving.scalars.size() == 8);
    for (std::size_t n = 0; n < 4; ++n) {
        CHECK(of_moving.scalars[n].name == of_fixed.scalars[n].name);
        CHECK(of_moving.scalars[n].value == of_fixed.scalars[n].value);
        CHECK(of_moving.scalars[4 + n].name == sea_names[n]);
    }
    CHECK(of_moving.scalars[4].value == 120.0);
    CHECK(of_moving.scalars[5].value == 80'000.0);
    CHECK(of_moving.scalars[6].value == 10'000.0);
    CHECK(of_moving.scalars[7].value == 5'000.0);
    CHECK(of_moving.fields.size() == of_fixed.fields.size());

    const fs::path path = tmp_path("snapshot_sea.lmsnap");
    lm::write_snapshot(path, of_fixed);
    CHECK(get_at<std::uint32_t>(read_file(path), 12) == 2);
    check_same(lm::world_from_snapshot(lm::read_snapshot(path), {}).world, fixed);

    lm::write_snapshot(path, of_moving);
    const std::string bytes = read_file(path);
    CHECK(get_at<std::uint32_t>(bytes, 12) == 3);
    const Snapshot read = lm::read_snapshot(path);
    CHECK(read.format_version == 3);
    const lm::World loaded = lm::world_from_snapshot(read, {}).world;
    CHECK(loaded.sea == moving.sea);
    check_same(loaded, moving);
    // A file that is read and written again keeps its version.
    lm::write_snapshot(path, read);
    CHECK(read_file(path) == bytes);
}

TEST_CASE("version 3 has the layout of version 2", "[io][snapshot]") {
    std::string bytes = sample_bytes("snapshot_version_2.lmsnap");
    Snapshot s = sample_snapshot();
    CHECK(s.least_version == 2);
    s.least_version = 3;
    const fs::path path = tmp_path("snapshot_version_3.lmsnap");
    lm::write_snapshot(path, s);
    set_at<std::uint32_t>(bytes, 12, 3);
    fix_header_crc(bytes);
    CHECK(read_file(path) == bytes);
    CHECK(lm::read_snapshot_head(path).nx == s.nx);

    CHECK(lm::read_snapshot(path).least_version == 3);
    CHECK(lm::read_snapshot(tmp_path("snapshot_version_2.lmsnap")).least_version == 2);
    // Version 1 is no longer written.
    write_file(path, version_1_bytes(s));
    CHECK(lm::read_snapshot(path).least_version == 2);
}

TEST_CASE("a version other than 2 or 3 is neither written nor read", "[io][snapshot]") {
    const fs::path path = tmp_path("snapshot_other_version.lmsnap");
    fs::remove(path);
    Snapshot s = sample_snapshot();
    for (const std::uint32_t version : {0u, 1u, 4u}) {
        CAPTURE(version);
        s.least_version = version;
        CHECK_THROWS_MATCHES(lm::write_snapshot(path, s), lm::SnapshotError,
                             MessageMatches(ContainsSubstring(
                                 "format version " + std::to_string(version) +
                                 " is not one this program writes")));
        CHECK_FALSE(fs::exists(path));
    }
    std::string bytes = sample_bytes("snapshot_version_4_src.lmsnap");
    set_at<std::uint32_t>(bytes, 12, 4);
    fix_header_crc(bytes);
    check_rejected("snapshot_version_4.lmsnap", bytes,
                   "format version 4 is newer than this program supports (3)");
    CHECK_THROWS_MATCHES(lm::read_snapshot_head(tmp_path("snapshot_version_4.lmsnap")),
                         lm::SnapshotError,
                         MessageMatches(ContainsSubstring("format version 4 is newer")));
}

TEST_CASE("a snapshot has the whole curve of the sea or none of it", "[sim][world]") {
    const Snapshot whole = lm::to_snapshot(moving_sea_world(), "");
    const auto refused = [](const Snapshot& s) {
        CHECK_THROWS_MATCHES(
            lm::world_from_snapshot(s, {}), std::invalid_argument,
            MessageMatches(ContainsSubstring("snapshot has only part of the sea's curve (sea_*)")));
    };
    for (const std::string& name : sea_names) {
        CAPTURE(name);
        Snapshot three = whole;
        std::erase_if(three.scalars,
                      [&](const lm::NamedScalar& scalar) { return scalar.name == name; });
        REQUIRE(three.scalars.size() == 7);
        refused(three);
        Snapshot one = whole;
        std::erase_if(one.scalars, [&](const lm::NamedScalar& scalar) {
            return scalar.name.starts_with("sea_") && scalar.name != name;
        });
        REQUIRE(one.scalars.size() == 5);
        refused(one);
    }
    Snapshot none = whole;
    std::erase_if(none.scalars,
                  [](const lm::NamedScalar& scalar) { return scalar.name.starts_with("sea_"); });
    CHECK(lm::world_from_snapshot(none, {}).world.sea == lm::SeaCurve{});
}

TEST_CASE("a bad curve of the sea is not saved, loaded or run", "[sim][world]") {
    const lm::World good = moving_sea_world();
    const Snapshot snapshot = lm::to_snapshot(good, "");
    const auto refused = [&snapshot](const std::string& name, double value,
                                     const std::string& message) {
        CAPTURE(name, value);
        CHECK_THROWS_MATCHES(lm::world_from_snapshot(with_scalar(snapshot, name, value), {}),
                             std::invalid_argument, MessageMatches(ContainsSubstring(message)));
    };
    const std::string no_length =
        "sea: a sea that moves needs a fall and a rise of more than 0 years";
    CHECK_NOTHROW(lm::world_from_snapshot(with_scalar(snapshot, "sea_high_yr", 0.0), {}));
    // A fixed sea is saved without a curve, so a fall of 0 does not belong in a file.
    const std::string no_fall =
        "snapshot scalar 'sea_fall_m' must be above 0: a fixed sea is saved without its curve";
    refused("sea_fall_m", 0.0, no_fall);
    refused("sea_fall_m", -1.0, no_fall);
    refused("sea_fall_yr", 0.0, no_length);
    refused("sea_rise_yr", 0.0, no_length);
    for (const char* length : {"sea_fall_yr", "sea_rise_yr", "sea_high_yr"}) {
        refused(length, -1.0, "sea: the fall and the three lengths must be finite and at least 0");
    }

    lm::World bad = good;
    bad.sea.rise_yr = 0.0;
    CHECK_THROWS_MATCHES(lm::to_snapshot(bad, ""), std::invalid_argument,
                         MessageMatches(ContainsSubstring(no_length)));
    const lm::World before = bad;
    CHECK_THROWS_MATCHES(step_once(bad, all_outlet, no_erosion, 1000.0 * year),
                         std::invalid_argument, MessageMatches(ContainsSubstring(no_length)));
    check_same(bad, before);
}

TEST_CASE("a time below 0 is refused where the sea moves, and only there", "[sim][world]") {
    lm::World fixed = lm::generate_world(small_config());
    lm::World moving = moving_sea_world();
    Snapshot early = lm::to_snapshot(moving, "");
    fixed.time_s = -year;
    moving.time_s = -year;
    early.time_s = -year;

    const auto too_early = MessageMatches(
        ContainsSubstring("a world whose sea moves needs a time of at least 0"));
    CHECK_NOTHROW(lm::world_from_snapshot(lm::to_snapshot(fixed, ""), {}));
    CHECK_THROWS_MATCHES(lm::to_snapshot(moving, ""), std::invalid_argument, too_early);
    CHECK_THROWS_MATCHES(lm::world_from_snapshot(early, {}), std::invalid_argument, too_early);

    // A step that ends after time 0 is refused too.
    const lm::World before = moving;
    CHECK_THROWS_MATCHES(step_once(moving, all_outlet, no_erosion, 1000.0 * year),
                         std::invalid_argument, too_early);
    check_same(moving, before);
    CHECK_NOTHROW(step_once(fixed, all_outlet, no_erosion, 1000.0 * year));
    moving.time_s = 0.0;
    CHECK_NOTHROW(step_once(moving, all_outlet, no_erosion, 1000.0 * year));
}
