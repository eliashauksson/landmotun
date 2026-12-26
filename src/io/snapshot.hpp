#pragma once

// Snapshot files (.lmsnap), decision D14.
//
// FILE FORMAT, VERSIONS 2 AND 3. This comment is the specification; the Python reader
// (tools/python/lmio.py) is written from it.
//
// VERSION 1 is the same without the scalar table: field_count follows
// config_text directly. It is still read, but no longer written.
//
// VERSION 3 has the layout of version 2. It says that a reader has to know the sea's
// curve (the scalars sea_*, sim/world.hpp): one that ignored it would run the world with a
// sea that stays at 0. It is written only for such worlds.
//
// All integers and floats (IEEE 754) are little-endian. There is no padding
// between header items.
//
//   Fixed offsets (these three keep their place in every future version):
//     offset  size
//          0     8  magic: 89 4C 4D 53 4E 41 50 0A  ("\x89LMSNAP\n")
//          8     4  u32 endian marker 0x01020304, i.e. bytes 04 03 02 01
//         12     4  u32 format version, 2 or 3 (or 1)
//
//   Rest of the header:
//         16     4  i32 nx, 1..65536
//         20     4  i32 ny, 1..65536
//         24     8  f64 dx_m, cell size in metres, finite, > 0
//         32     8  f64 origin_x_m, finite
//         40     8  f64 origin_y_m, finite
//         48     8  f64 time_s, simulation time in seconds, finite
//         56    32  u64[4] xoshiro256** state, not all zero
//         88        string program_version
//                   string config_text
//                     (a string is a u32 byte count, then that many bytes of
//                     UTF-8, with no terminator)
//                   u32 scalar_count, 0..1024                     (from version 2)
//                   scalar_count entries, each:                   (from version 2)
//                     u16 name length, 1..255, then the name bytes (UTF-8),
//                       different from every other scalar name
//                     f64 value, finite
//                   u32 field_count, 0..1024
//                   field_count table entries, each:
//                     u16 name length, 1..255, then the name bytes (UTF-8),
//                       different from every other field name
//                     u32 type, 1 = f64 (no other types in version 1)
//                     u64 data offset from the start of the file
//                     u64 data length in bytes, nx * ny * 8
//                     u32 CRC-32 of the data
//                   u32 header CRC-32, over every byte before this one
//
//   Zero bytes up to the next multiple of 8.
//
//   The data of each field, in table order with nothing in between: nx * ny
//   values, row-major with i (east) fastest, so cell (i, j) is value number
//   j * nx + i. The first row is the southern one (j = 0). The file ends right
//   after the last field.
//
// The offsets are therefore fully determined; a reader rejects any others.
// CRC-32 is the one of zlib (core/hash.hpp).
//
// Adding a field or a scalar, under a new name, does not change the version:
// readers list the ones they do not know. Changing the layout, or adding a
// type, does, and so does what an older program must not run without (VERSION 3).

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "core/snapshot.hpp"

namespace lm {

// The newest version that is read and written. Which one a snapshot is written as is its
// least_version.
inline constexpr std::uint32_t snapshot_format_version = 3;

// what() is "<path>: <problem>".
class SnapshotError : public std::runtime_error {
public:
    SnapshotError(const std::filesystem::path& path, const std::string& problem)
        : std::runtime_error(path.string() + ": " + problem) {}
};

// Writes snapshot to path, replacing any file there. The same snapshot always
// gives the same bytes. Throws SnapshotError if the snapshot breaks a limit
// above, has a least_version other than 2 or 3, or a field's grid differs from the
// snapshot's (nothing is written then), or if the file cannot be written.
void write_snapshot(const std::filesystem::path& path, const Snapshot& snapshot);

// Reads a whole snapshot and verifies both kinds of checksum. The magic word,
// endian marker and version are checked first, in that order, so a file from a
// newer program is reported as such whatever else it holds. least_version is 2 for a file of
// version 1, else the file's. Throws SnapshotError.
Snapshot read_snapshot(const std::filesystem::path& path);

struct SnapshotHead {
    int nx = 0;
    int ny = 0;
    double dx_m = 0.0;
    double time_s = 0.0;
};

// Reads the first 56 bytes only: magic, endian marker, version, grid and time. No checksum is
// checked, so what follows them can still be damaged. Throws SnapshotError for a file that is
// shorter, for one that read_snapshot refuses by these bytes, and for one that cannot be read.
SnapshotHead read_snapshot_head(const std::filesystem::path& path);

}  // namespace lm
