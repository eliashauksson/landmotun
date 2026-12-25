#pragma once

// The settings that make a new map ([map], [terrain], [boundary], [climate], [uplift] and
// [geology]) as the app's New map page shows and changes them: 16 numbers, 4 whole numbers and
// the 4 edges. Their names and ranges are in the help table (io/settings_help.hpp).

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/config.hpp"
#include "io/settings_help.hpp"
#include "session/number_settings.hpp"

namespace lm {

// The 6 numbers that are always on the page, then the 10 behind "more settings"; both group by
// group.
std::span<const NumberSetting> new_map_main_numbers();
std::span<const NumberSetting> new_map_more_numbers();

struct WholeSetting {
    std::string_view section;  // as in settings_help
    std::string_view key;
    std::uint64_t (*value)(const Config&);
    void (*set)(Config&, std::uint64_t);  // to a value of its range
};

// seed, octaves, nx, ny.
std::span<const WholeSetting> new_map_whole_numbers();

// What the help table allows for it.
IntegerRange whole_range(const WholeSetting& setting);

struct EdgeSetting {
    std::string_view key;  // of [boundary]
    EdgeKind BoundaryConfig::*edge;
};

// west, east, south, north.
std::span<const EdgeSetting> new_map_edges();

// base with the six tables of from.
Config with_new_map(const Config& base, const Config& from);

// Why the setting's value in config is refused (refusal), whatever the edges are: all of them
// closed has a message of its own, and no number is to blame for it.
std::optional<std::string> new_map_refusal(const NumberSetting& setting, Config config);

// The map with this many cells on its longer side and the same shape: the shorter side is
// rounded and has at least 2.
MapConfig with_cells(MapConfig map, int longer);

// What was typed as a whole number from least to most: digits only.
std::optional<std::uint64_t> typed_whole(std::string_view text, std::uint64_t least,
                                         std::uint64_t most);

}  // namespace lm
