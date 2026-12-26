#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "core/config.hpp"
#include "core/snapshot.hpp"
#include "io/toml_subset.hpp"  // lm::ConfigError

namespace lm {

// Reads a config from text in the TOML subset of io/toml_subset.hpp.
//
// Every table and key of Config is required, and anything else is an error.
// A key that holds a double also accepts an integer of magnitude up to 2^53,
// which converts exactly. An integer key does not accept a float.
//
// Throws ConfigError at the first problem. Checks run in this order, so that
// a misspelt key is reported as unknown rather than as a missing key:
//   1. syntax, over the whole text
//   2. unknown tables and keys, in file order
//   3. missing tables and keys
//   4. types and ranges
// The error's line is that of the offending key or table header. A missing key
// gets its table's header line; a missing table gets line 0.
Config parse_config(std::string_view text, std::string_view source);

// parse_config on a file's contents, with the path as the source name.
// A file that cannot be read is a ConfigError with line 0.
Config load_config(const std::filesystem::path& path);

// The config as text that parse_config reads back to an equal Config, with
// every key written out. header_comment goes at the top, each of its lines as
// a "#" comment; it must be valid UTF-8 without other control characters.
// The cell size is added as a comment too, since it is derived, not a key.
// The values must be ones parse_config accepts; only what cannot be written at
// all throws std::invalid_argument, whose message begins with "[table] key": a
// seed above 2^63-1, or a number that is not finite.
std::string format_config(const Config& config, std::string_view header_comment);

// The header_comment for the resolved config of a generated map, naming this
// program version. lmcli and the app both use it.
std::string resolved_config_header();

// For a Config built in memory (the app's settings): throws ConfigError
// unless parse_config would accept every value. The error has source
// "settings", line 0, and the same message() as for a config file. The ranges
// are not repeated here: the config is formatted and parsed.
void check_config(const Config& config);

// What check_config refuses in config, as its message(), or nothing.
std::optional<std::string> config_problem(const Config& config);

// parse_config of the config text a snapshot records, which may be older than
// the keys of today: without the fade keys (before S31) both are read as 0,
// without [delta] (before S32) the result has fallback's, unchecked, without
// k_sediment and g_sediment (before S33) they are the text's k and g, and without
// [geology] (before S34) it has fallback's, unchecked, with hard_fraction 0:
// uniform rock. A [delta] without roughness (before S41b) is read with 0, one
// without kept_share (before AF3) with 1 and one without lake_topset_slope (before
// S54) with 0, and an [erosion] without channel_area_m2 (before AF1) or without
// gravel_scale_m (before S55) with 0. A text without [valley_floors] (before S56) is read
// with both rates 0, which is no floors, and fallback's belt, unchecked. An [uplift] without
// sinking_share (before S61) is read with 0, which is no sinking, and fallback's smoothing,
// full rise height and full sinking depth, unchecked. A text without [sea] (before S62) is
// read with a fall of 0, which is a sea that stays at 0, and fallback's three lengths, unchecked.
Config parse_stored_config(const std::string& text, std::string_view source,
                           const Config& fallback);

// The settings to show after loading a snapshot. They only describe the loaded
// map: its state comes from the snapshot's header and fields.
struct SnapshotSettings {
    Config config;
    std::string note;  // empty if config is the one stored in the snapshot
};

// If the snapshot's config_text parses and its nx, ny and dx_m() equal the
// header's exactly, that config. Generating from it then gives the saved grid
// to the last bit, which nx * dx as a width does not always do.
// Otherwise the map settings come from the header (width_m = nx * dx), all the
// other settings from fallback, and note says why. That covers every snapshot
// saved before [time] and [uplift] existed. A config text older than today's keys is
// read as parse_stored_config says.
SnapshotSettings settings_from_snapshot(const Snapshot& snapshot, const Config& fallback);

}  // namespace lm
