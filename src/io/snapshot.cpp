#include "io/snapshot.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <limits>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/hash.hpp"

namespace lm {

namespace {

namespace fs = std::filesystem;

// Values are copied to and from the file as raw bytes.
static_assert(std::endian::native == std::endian::little, "big-endian not supported");
static_assert(sizeof(double) == 8);

constexpr std::string_view magic = "\x89LMSNAP\n";
constexpr std::uint32_t endian_marker = 0x01020304u;
constexpr std::uint32_t swapped_endian_marker = 0x04030201u;
constexpr std::size_t fixed_prefix_size = 16;  // magic, endian marker, version
constexpr std::size_t head_size = 56;          // up to the time
constexpr std::uint32_t type_f64 = 1;
constexpr int max_cells_per_side = 65536;
constexpr std::size_t max_fields = 1024;
constexpr std::size_t max_scalars = 1024;
constexpr std::size_t max_name_length = 255;
constexpr std::uint64_t alignment = 8;

constexpr std::uint64_t align_up(std::uint64_t n) {
    return (n + alignment - 1) / alignment * alignment;
}

// Of the values in the first head_size bytes.
void check_head_values(const fs::path& path, const Snapshot& s) {
    if (s.nx < 1 || s.nx > max_cells_per_side || s.ny < 1 || s.ny > max_cells_per_side) {
        throw SnapshotError(path, "grid size " + std::to_string(s.nx) + " x " +
                                      std::to_string(s.ny) + " is outside 1..65536");
    }
    if (!(std::isfinite(s.dx_m) && s.dx_m > 0.0)) {
        throw SnapshotError(path, "cell size must be finite and positive");
    }
    if (!(std::isfinite(s.origin_x_m) && std::isfinite(s.origin_y_m))) {
        throw SnapshotError(path, "grid origin must be finite");
    }
    if (!std::isfinite(s.time_s)) {
        throw SnapshotError(path, "simulation time must be finite");
    }
}

// Header limits shared by the writer and the reader, so the writer cannot
// produce a file the reader refuses.
void check_header_values(const fs::path& path, const Snapshot& s) {
    check_head_values(path, s);
    if (std::ranges::all_of(s.rng_state, [](std::uint64_t word) { return word == 0; })) {
        throw SnapshotError(path, "random generator state is all zero, which is not valid");
    }
}

// what is "field" or "scalar"; each kind has its own set of names.
void check_name(const fs::path& path, const char* what, const std::string& name,
                std::unordered_set<std::string>& seen) {
    if (name.empty() || name.size() > max_name_length) {
        throw SnapshotError(path, std::string(what) + " name must be 1..255 bytes long, got " +
                                      std::to_string(name.size()));
    }
    if (!seen.insert(name).second) {
        throw SnapshotError(path,
                            "duplicate " + std::string(what) + " name '" + name + "'");
    }
}

void check_scalars(const fs::path& path, const std::vector<NamedScalar>& scalars) {
    std::unordered_set<std::string> names;
    for (const NamedScalar& scalar : scalars) {
        check_name(path, "scalar", scalar.name, names);
        if (!std::isfinite(scalar.value)) {
            throw SnapshotError(path, "scalar '" + scalar.name + "' is not finite");
        }
    }
}

// --- Writing ----------------------------------------------------------------

// Appends the raw (little-endian) bytes of a number.
template <typename T>
void put(std::string& out, T value) {
    static_assert(std::is_arithmetic_v<T>);
    std::array<char, sizeof(T)> bytes{};
    std::memcpy(bytes.data(), &value, sizeof(T));
    out.append(bytes.data(), bytes.size());
}

void put_string(const fs::path& path, std::string& out, const std::string& text) {
    if (text.size() > UINT32_MAX) {
        throw SnapshotError(path, "a header string is longer than 4 GiB");
    }
    put(out, static_cast<std::uint32_t>(text.size()));
    out += text;
}

// --- Reading ----------------------------------------------------------------

// Reads the header front to back, never past the end of the file.
class Cursor {
public:
    Cursor(const fs::path& path, std::string_view bytes, std::size_t pos)
        : path_(path), bytes_(bytes), pos_(pos) {}

    std::string_view take(std::size_t count) {
        if (count > bytes_.size() - pos_) {
            throw SnapshotError(path_, "file is truncated or damaged: the header runs past "
                                       "the end of the file");
        }
        const std::string_view part = bytes_.substr(pos_, count);
        pos_ += count;
        return part;
    }

    template <typename T>
    T get() {
        static_assert(std::is_arithmetic_v<T>);
        T value{};
        std::memcpy(&value, take(sizeof(T)).data(), sizeof(T));
        return value;
    }

    std::string get_string() {
        const auto length = get<std::uint32_t>();
        return std::string(take(length));
    }

    std::size_t position() const { return pos_; }

private:
    const fs::path& path_;
    std::string_view bytes_;
    std::size_t pos_;  // <= bytes_.size()
};

// The file's first bytes: all of them, or at most this many.
std::string read_file(const fs::path& path,
                      std::uintmax_t most = std::numeric_limits<std::uintmax_t>::max()) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        throw SnapshotError(path, "cannot read: not a file");
    }
    const std::uintmax_t size = std::min(fs::file_size(path, ec), most);
    std::ifstream in(path, std::ios::binary);
    if (ec || !in) {
        throw SnapshotError(path, "cannot open for reading");
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!in) {
        throw SnapshotError(path, "error while reading");
    }
    return bytes;
}

// Reads what stands in the first head_size bytes into snapshot, once the magic, the endian
// marker and the version are found right. The values are not checked. The cursor it returns stands
// behind them.
Cursor read_head(const fs::path& path, std::string_view bytes, Snapshot& snapshot) {
    if (bytes.size() < fixed_prefix_size) {
        throw SnapshotError(path, "not a landmotun snapshot: only " +
                                      std::to_string(bytes.size()) + " bytes long");
    }
    if (!bytes.starts_with(magic)) {
        throw SnapshotError(path, "not a landmotun snapshot: wrong magic word");
    }
    Cursor cursor(path, bytes, magic.size());
    const auto marker = cursor.get<std::uint32_t>();
    if (marker == swapped_endian_marker) {
        throw SnapshotError(path, "written big-endian, which is not supported");
    }
    if (marker != endian_marker) {
        throw SnapshotError(path, "damaged: bad endian marker");
    }
    const auto version = cursor.get<std::uint32_t>();
    if (version > snapshot_format_version) {
        throw SnapshotError(path, "format version " + std::to_string(version) +
                                      " is newer than this program supports (" +
                                      std::to_string(snapshot_format_version) + ")");
    }
    if (version == 0) {
        throw SnapshotError(path, "invalid format version " + std::to_string(version));
    }
    snapshot.format_version = version;
    snapshot.nx = cursor.get<std::int32_t>();
    snapshot.ny = cursor.get<std::int32_t>();
    snapshot.dx_m = cursor.get<double>();
    snapshot.origin_x_m = cursor.get<double>();
    snapshot.origin_y_m = cursor.get<double>();
    snapshot.time_s = cursor.get<double>();
    return cursor;
}

struct TableEntry {
    std::string name;
    std::uint32_t type = 0;
    std::uint64_t offset = 0;
    std::uint64_t length = 0;
    std::uint32_t crc = 0;
};

}  // namespace

void write_snapshot(const fs::path& path, const Snapshot& snapshot) {
    if (snapshot.least_version < 2 || snapshot.least_version > snapshot_format_version) {
        throw SnapshotError(path, "format version " + std::to_string(snapshot.least_version) +
                                      " is not one this program writes");
    }
    check_header_values(path, snapshot);
    if (snapshot.scalars.size() > max_scalars) {
        throw SnapshotError(path, "more than 1024 scalars");
    }
    check_scalars(path, snapshot.scalars);
    if (snapshot.fields.size() > max_fields) {
        throw SnapshotError(path, "more than 1024 fields");
    }
    std::unordered_set<std::string> names;
    for (const NamedField& field : snapshot.fields) {
        check_name(path, "field", field.name, names);
        const Field2D<double>& f = field.data;
        if (f.nx() != snapshot.nx || f.ny() != snapshot.ny || f.dx() != snapshot.dx_m ||
            f.origin_x() != snapshot.origin_x_m || f.origin_y() != snapshot.origin_y_m) {
            throw SnapshotError(path, "field '" + field.name +
                                          "' is on a different grid from the snapshot");
        }
    }

    const std::uint64_t data_length = static_cast<std::uint64_t>(snapshot.nx) *
                                      static_cast<std::uint64_t>(snapshot.ny) * sizeof(double);

    std::string header(magic);
    put(header, endian_marker);
    put(header, snapshot.least_version);
    put(header, static_cast<std::int32_t>(snapshot.nx));
    put(header, static_cast<std::int32_t>(snapshot.ny));
    put(header, snapshot.dx_m);
    put(header, snapshot.origin_x_m);
    put(header, snapshot.origin_y_m);
    put(header, snapshot.time_s);
    for (const std::uint64_t word : snapshot.rng_state) {
        put(header, word);
    }
    put_string(path, header, snapshot.program_version);
    put_string(path, header, snapshot.config_text);
    put(header, static_cast<std::uint32_t>(snapshot.scalars.size()));
    for (const NamedScalar& scalar : snapshot.scalars) {
        put(header, static_cast<std::uint16_t>(scalar.name.size()));
        header += scalar.name;
        put(header, scalar.value);
    }
    put(header, static_cast<std::uint32_t>(snapshot.fields.size()));

    // The first data offset depends on the header's length, so work that out
    // before writing the table. Each entry is its name plus 26 bytes.
    std::uint64_t header_size = header.size() + sizeof(std::uint32_t);  // + header CRC
    for (const NamedField& field : snapshot.fields) {
        header_size += 2 + field.name.size() + 4 + 8 + 8 + 4;
    }
    const std::uint64_t data_start = align_up(header_size);

    std::uint64_t offset = data_start;
    for (const NamedField& field : snapshot.fields) {
        put(header, static_cast<std::uint16_t>(field.name.size()));
        header += field.name;
        put(header, type_f64);
        put(header, offset);
        put(header, data_length);
        put(header, crc32(std::as_bytes(field.data.values())));
        offset += data_length;  // a multiple of 8, so the next one stays aligned
    }
    put(header, crc32(std::as_bytes(std::span(header))));
    header.resize(static_cast<std::size_t>(data_start), '\0');

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw SnapshotError(path, "cannot open for writing");
    }
    out.write(header.data(), static_cast<std::streamsize>(header.size()));
    for (const NamedField& field : snapshot.fields) {
        // An array of doubles has no padding, so this writes only values.
        const auto bytes = std::as_bytes(field.data.values());
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    out.close();
    if (!out) {
        throw SnapshotError(path, "error while writing");
    }
}

SnapshotHead read_snapshot_head(const fs::path& path) {
    Snapshot head;
    read_head(path, read_file(path, head_size), head);
    check_head_values(path, head);
    return {.nx = head.nx, .ny = head.ny, .dx_m = head.dx_m, .time_s = head.time_s};
}

Snapshot read_snapshot(const fs::path& path) {
    const std::string file = read_file(path);
    const std::string_view bytes = file;

    // Parse the whole header, then check its CRC, and only then trust what it
    // says. Until then, only lengths are used, each checked against the file.
    Snapshot snapshot;
    Cursor cursor = read_head(path, bytes, snapshot);
    const std::uint32_t version = snapshot.format_version;
    snapshot.least_version = std::max(std::uint32_t{2}, version);
    for (std::uint64_t& word : snapshot.rng_state) {
        word = cursor.get<std::uint64_t>();
    }
    snapshot.program_version = cursor.get_string();
    snapshot.config_text = cursor.get_string();
    if (version >= 2) {
        const auto scalar_count = cursor.get<std::uint32_t>();
        if (scalar_count > max_scalars) {
            throw SnapshotError(path, "damaged: scalar count " + std::to_string(scalar_count) +
                                          " is above 1024");
        }
        snapshot.scalars.resize(scalar_count);
        for (NamedScalar& scalar : snapshot.scalars) {
            const auto name_length = cursor.get<std::uint16_t>();
            scalar.name = std::string(cursor.take(name_length));
            scalar.value = cursor.get<double>();
        }
    }
    const auto field_count = cursor.get<std::uint32_t>();
    if (field_count > max_fields) {
        throw SnapshotError(path, "damaged: field count " + std::to_string(field_count) +
                                      " is above 1024");
    }
    std::vector<TableEntry> table(field_count);
    for (TableEntry& entry : table) {
        const auto name_length = cursor.get<std::uint16_t>();
        entry.name = std::string(cursor.take(name_length));
        entry.type = cursor.get<std::uint32_t>();
        entry.offset = cursor.get<std::uint64_t>();
        entry.length = cursor.get<std::uint64_t>();
        entry.crc = cursor.get<std::uint32_t>();
    }
    const std::size_t crc_position = cursor.position();
    const auto header_crc = cursor.get<std::uint32_t>();
    if (crc32(std::as_bytes(std::span(bytes.substr(0, crc_position)))) != header_crc) {
        throw SnapshotError(path, "header checksum mismatch: the file is damaged");
    }
    check_header_values(path, snapshot);
    check_scalars(path, snapshot.scalars);

    const std::size_t header_end = cursor.position();
    const std::uint64_t data_start = align_up(header_end);
    if (data_start > bytes.size()) {
        throw SnapshotError(path, "file is truncated");
    }
    const auto padding = bytes.substr(header_end, static_cast<std::size_t>(data_start) - header_end);
    if (padding.find_first_not_of('\0') != std::string_view::npos) {
        throw SnapshotError(path, "damaged: padding after the header is not zero");
    }

    // At most 65536 * 65536 * 8 = 2^35, so no overflow.
    const std::uint64_t data_length = static_cast<std::uint64_t>(snapshot.nx) *
                                      static_cast<std::uint64_t>(snapshot.ny) * sizeof(double);

    // Check the whole table against the file before allocating any field.
    std::unordered_set<std::string> names;
    std::uint64_t offset = data_start;  // always <= bytes.size()
    for (const TableEntry& entry : table) {
        check_name(path, "field", entry.name, names);
        const std::string what = "field '" + entry.name + "'";
        if (entry.type != type_f64) {
            throw SnapshotError(path, what + ": unknown type code " + std::to_string(entry.type));
        }
        if (entry.length != data_length) {
            throw SnapshotError(path, what + ": data length " + std::to_string(entry.length) +
                                          " does not match the grid (" +
                                          std::to_string(data_length) + " bytes)");
        }
        if (entry.offset != offset) {
            throw SnapshotError(path, what + ": data offset " + std::to_string(entry.offset) +
                                          ", expected " + std::to_string(offset));
        }
        if (entry.length > bytes.size() - offset) {
            throw SnapshotError(path, what + ": file is truncated");
        }
        offset += entry.length;
    }
    if (offset != bytes.size()) {
        throw SnapshotError(path, std::to_string(bytes.size() - offset) +
                                      " unexpected bytes after the last field");
    }

    snapshot.fields.reserve(table.size());
    for (TableEntry& entry : table) {
        const std::string_view data = bytes.substr(static_cast<std::size_t>(entry.offset),
                                                   static_cast<std::size_t>(entry.length));
        if (crc32(std::as_bytes(std::span(data))) != entry.crc) {
            throw SnapshotError(path, "field '" + entry.name +
                                          "': checksum mismatch, the data is damaged");
        }
        Field2D<double> field(snapshot.nx, snapshot.ny, snapshot.dx_m, snapshot.origin_x_m,
                              snapshot.origin_y_m);
        std::memcpy(field.values().data(), data.data(), data.size());
        snapshot.fields.push_back({std::move(entry.name), std::move(field)});
    }
    return snapshot;
}

}  // namespace lm
