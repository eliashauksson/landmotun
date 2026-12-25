#include "session/world_files.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <system_error>

#include "core/colour_scales.hpp"
#include "core/sea_level.hpp"
#include "core/view3d.hpp"
#include "io/preview.hpp"
#include "io/screenshot.hpp"
#include "session/map_preview.hpp"
#include "sim/hillshade.hpp"

namespace lm {

namespace {

namespace fs = std::filesystem;

constexpr const char* extension = ".lmsnap";
constexpr std::size_t longest_name = 100;  // bytes; a file system takes 255
constexpr double least_river_m2 = 1e6;
constexpr double least_river_blocks = 100.0;

struct Block {
    bool water = false;
    double drains_m2 = 0.0;  // the most that a dry cell of it does
};

// The cells from (i, j) up to (i_end, j_end), without these.
Block read_block(const MapData& map, int i_begin, int j_begin, int i_end, int j_end) {
    const DepressionFill& fill = map.water->fill;
    Block block;
    int wet = 0;
    for (int j = j_begin; j < j_end; ++j) {
        for (int i = i_begin; i < i_end; ++i) {
            if (drawn_water(fill.lake_depth(i, j), fill.sea(i, j) != 0) != 0.0) {
                ++wet;
            } else {
                block.drains_m2 =
                    std::max(block.drains_m2, map.water->drainage.area_m2(i, j));
            }
        }
    }
    block.water = 2 * wet > (i_end - i_begin) * (j_end - j_begin);
    return block;
}

}  // namespace

std::string world_name(const fs::path& path) {
    return path.extension() == extension ? path.stem().string() : path.filename().string();
}

fs::path world_picture_path(const fs::path& path) {
    return path.parent_path() / (world_name(path) + ".png");
}

WorldFile world_file(const fs::path& path) {
    WorldFile file{.path = path,
                   .name = world_name(path),
                   .head = {},
                   .problem = {},
                   .bytes = 0,
                   .written = {},
                   .has_picture = false};
    std::error_code error;
    if (const std::uintmax_t bytes = fs::file_size(path, error); !error) {
        file.bytes = bytes;
    }
    if (const fs::file_time_type written = fs::last_write_time(path, error); !error) {
        file.written = written;
    }
    file.has_picture = fs::is_regular_file(world_picture_path(path), error);
    try {
        const SnapshotHead head = read_snapshot_head(path);
        if (std::min(head.nx, head.ny) < 2 || std::max(head.nx, head.ny) > 16384) {
            file.problem = std::format("grid {} x {} is outside the app's 2..16384 cells per side",
                                       head.nx, head.ny);
        } else {
            file.head = head;
        }
    } catch (const SnapshotError& refused) {
        file.problem = refused.what();
    }
    return file;
}

std::vector<WorldFile> list_worlds(const fs::path& folder) {
    std::vector<WorldFile> worlds;
    std::error_code error;
    for (fs::directory_iterator entry(folder, error), end; !error && entry != end;
         entry.increment(error)) {
        std::error_code unknown;
        if (entry->path().extension() == extension && entry->is_regular_file(unknown)) {
            worlds.push_back(world_file(entry->path()));
        }
    }
    std::ranges::sort(worlds, [](const WorldFile& a, const WorldFile& b) {
        return a.written != b.written ? a.written > b.written : a.name < b.name;
    });
    return worlds;
}

std::string suggested_name(std::uint64_t seed, double age_yr) {
    const std::string start = seed == 0 ? "world-" : "seed-" + std::to_string(seed) + "-";
    const double years = std::round(age_yr);
    if (years < 1e3) {
        return start + std::format("{:.0f}yr", years);
    }
    if (const double kyr = std::round(years / 100.0) / 10.0; kyr < 1e3) {
        return start + std::format("{}kyr", kyr);
    }
    return start + std::format("{}Myr", std::round(years / 1e4) / 100.0);
}

std::optional<std::string> name_problem(std::string_view name) {
    if (name.empty()) {
        return "the world needs a name";
    }
    if (name.size() > longest_name) {
        return std::format("the name is longer than {} bytes", longest_name);
    }
    if (name.front() == '.') {
        return "a name cannot begin with a point";
    }
    if (name.find('/') != std::string_view::npos) {
        return "a name cannot have a / in it";
    }
    if (std::ranges::any_of(name, [](char c) {
            return static_cast<unsigned char>(c) < 0x20 || c == 0x7f;
        })) {
        return "a name cannot have a line break or another control character in it";
    }
    return std::nullopt;
}

WorldPicture world_picture(const MapData& map, int most_pixels) {
    const Field2D<double>& z = map.elevation;
    const int n = (std::max(z.nx(), z.ny()) + most_pixels - 1) / most_pixels;
    WorldPicture picture{.width = (z.nx() + n - 1) / n, .height = (z.ny() + n - 1) / n, .rgb = {}};
    const double block_m = n * z.dx();
    const double river_m2 = std::max(least_river_m2, least_river_blocks * block_m * block_m);
    Rgb river{};
    for (std::size_t c = 0; c < river.size(); ++c) {
        river[c] = 0.5 * (river_small_colour[c] + river_large_colour[c]);
    }
    Field2D<double> ground(picture.width, picture.height, block_m / picture_steeper);
    for (int y = 0; y < picture.height; ++y) {
        for (int x = 0; x < picture.width; ++x) {
            ground(x, y) = z(x * n, y * n);
        }
    }
    const Field2D<double> shade = hillshade(ground);
    const double above_sea_m = *std::ranges::max_element(z.values()) - sea_level_m;
    picture.rgb.reserve(3 * ground.size());
    for (int y = picture.height - 1; y >= 0; --y) {
        for (int x = 0; x < picture.width; ++x) {
            const Block block = read_block(map, x * n, y * n, std::min((x + 1) * n, z.nx()),
                                           std::min((y + 1) * n, z.ny()));
            if (block.water) {
                add_pixel(picture.rgb, terrain_water_colour, 1.0);
            } else if (block.drains_m2 >= river_m2) {
                add_pixel(picture.rgb, river, 1.0);
            } else {
                const double height_m = ground(x, y) - sea_level_m;
                add_pixel(picture.rgb,
                          ramp_colour(above_sea_m > 0.0 ? height_m / above_sea_m : 0.0),
                          picture_light(shade(x, y)));
            }
        }
    }
    return picture;
}

fs::path write_world(const MapData& map, const fs::path& folder, std::string_view name) {
    fs::create_directories(folder);
    const fs::path path = unused_path(folder, std::string(name) + extension);
    Snapshot snapshot = to_snapshot(map.world, map.config_text);
    add_drainage_fields(snapshot, map.water->drainage);
    add_lake_depth_field(snapshot, map.water->fill);
    write_snapshot(path, snapshot);
    return path;
}

fs::path unused_folder(const fs::path& folder, std::string_view name) {
    fs::path path = folder / name;
    for (int k = 2; fs::exists(path); ++k) {
        path = folder / (std::string(name) + "-" + std::to_string(k));
    }
    return path;
}

}  // namespace lm
