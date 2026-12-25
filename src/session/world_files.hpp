#pragma once

// The files of the app's saved worlds: which there are, what they are called, and the small
// picture beside each, name.png beside name.lmsnap. No SDL or GL.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "io/snapshot.hpp"
#include "session/map_data.hpp"

namespace lm {

struct WorldFile {
    std::filesystem::path path;
    std::string name;                  // world_name(path)
    std::optional<SnapshotHead> head;  // nothing: the app cannot read it
    std::string problem;               // why it cannot
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type written;
    bool has_picture = false;
};

// The files in folder whose names end in .lmsnap, newest first, those of the same time by name.
// Only the first bytes of each are read (read_snapshot_head). None if the folder cannot be read.
std::vector<WorldFile> list_worlds(const std::filesystem::path& folder);

// A world whose grid the app does not load (outside 2 to 16384 cells a side) counts as one that
// cannot be read.
WorldFile world_file(const std::filesystem::path& path);

// The file's name without .lmsnap, and the path of the picture beside it.
std::string world_name(const std::filesystem::path& path);
std::filesystem::path world_picture_path(const std::filesystem::path& path);

// A name from the seed and the age: "seed-1-500yr" below 1,000 yr, then "seed-1-400.5kyr" with at
// most one digit after the point, and from what would round to 1,000 kyr on "seed-1-1.25Myr" with
// at most two. Seed 0, which a file without a seed gets too, gives "world-400kyr".
std::string suggested_name(std::uint64_t seed, double age_yr);

// Why a name cannot be a file's, or nothing: empty, over 100 bytes, a leading '.', a '/' or a
// control character.
std::optional<std::string> name_problem(std::string_view name);

struct WorldPicture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgb;  // north-up
};

// The map in blocks of n x n cells, one a pixel, with the smallest n that gives at most most_pixels
// on the longer side. The last blocks to the east and north may be cut; they count the cells they
// have. A block is
//   water (sea or a lake that is drawn, core/view3d.hpp) if more than half of its cells are;
//   else a river if one of its dry cells drains at least 1 km2 and at least the area of 100 blocks,
//   so that a wide map is not all rivers;
//   else land: the height of its south-west cell on ramp_colour, from sea level to the map's
//   highest cell, in THE LIGHT ON A SMALL PICTURE (map_preview.hpp).
WorldPicture world_picture(const MapData& map, int most_pixels = 256);

// Writes folder/name.lmsnap, or name-2.lmsnap and so on if that exists, creating the folder, and
// returns the path. The file holds the world, map.config_text and, as `lmcli route --save`
// writes them, the water's records for scripts. Throws what write_snapshot throws.
std::filesystem::path write_world(const MapData& map, const std::filesystem::path& folder,
                                  std::string_view name);

// folder/name, or folder/name-2 and so on: the first that does not exist. (unused_path would put
// the number before the last point of 1.25Myr.)
std::filesystem::path unused_folder(const std::filesystem::path& folder, std::string_view name);

}  // namespace lm
