#pragma once

// What each setting means, for the app's panel "Help" and at the mouse: every
// config key, and the app's view controls and run settings. A world's tile, the answers to
// the question before a world is replaced, an x that closes, and what opens a group or a topic
// ("7 more") have no entry. And the app's keys, for the same panel and `landmotun --help`.
// Plain data, here and not in the app so that the tests can read it.
//
// A config key's entry restates the values parse_config (io/config.hpp) accepts.
// tests/test_settings_help.cpp checks that every key has an entry and that
// parse_config agrees with each stated range. Nothing can list the app's own
// controls, so a new one needs an entry here, shown by explain
// (apps/landmotun/help.hpp), and a new key a line in key_help.

#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

namespace lm {

// A number from lo to hi, hi included. lo is included unless above_lo.
struct RealRange {
    double lo = 0.0;
    bool above_lo = false;     // values must be greater than lo
    std::optional<double> hi;  // none: no upper limit
};

// A whole number from lo to hi.
struct IntegerRange {
    std::int64_t lo = 0;
    std::int64_t hi = 0;
};

// One of the edge_kind_name strings (core/config.hpp).
struct EdgeChoice {};

// std::monostate: not a config key, so no range is stated.
using AllowedValues = std::variant<std::monostate, RealRange, IntegerRange, EdgeChoice>;

// The parts of the panel "Help" below its keys, in their order there.
enum class HelpTopic { running, looking, processes, new_map, worlds };

struct SettingHelp {
    // A config table, or "view" or "run" for the app's own controls.
    std::string_view section;
    std::string_view key;   // the TOML key, or what the control is called
    std::string_view unit;  // empty if it has none
    AllowedValues allowed;
    HelpTopic topic;
    std::string_view name;           // on screen; empty if the key says it
    std::string_view text;           // at the mouse and in the panel: at most 150 characters
    std::string_view more = {};      // what else there is to know, in the panel only
    std::string_view shortcut = {};  // the key that does the same, one of key_help's
};

// Every entry, topic by topic. Those of the processes and of a new map's numbers stand in the
// order of their tables (session/process_settings.hpp, session/new_map_settings.hpp), and what
// is in neither before them.
std::span<const SettingHelp> settings_help();

// "erosion.k"
std::string config_key(std::string_view section, std::string_view key);

// The entry for a section and key, or nullptr.
const SettingHelp* find_setting_help(std::string_view section, std::string_view key);

// What it is called on screen: its name, or its key where it has none.
std::string_view shown_name(const SettingHelp& entry);

// What the entry allows, which has to be a Range: RealRange or IntegerRange.
template <typename Range>
const Range& allowed_range(std::string_view section, std::string_view key) {
    const SettingHelp* help = find_setting_help(section, key);
    const Range* range = help == nullptr ? nullptr : std::get_if<Range>(&help->allowed);
    if (range == nullptr) {
        throw std::logic_error("no range in the help table for " + std::string(key));
    }
    return *range;
}

// The allowed values in words; empty for std::monostate.
std::string describe(const AllowedValues& allowed);

struct KeyHelp {
    std::string_view keys;  // as shown: "Ctrl+S"
    std::string_view does;
    bool mouse = false;
};

// The app's keys and what the mouse does, in the order shown. README's table of keys repeats
// them word for word, which tests/test_settings_help.cpp checks.
std::span<const KeyHelp> key_help();

// The same for `landmotun --help`: one line each, the columns aligned.
std::string key_help_text();

// A message of check_config (io/config.hpp) with the settings' names in place of their keys:
// "[erosion] k must be finite" becomes "cut rock must be finite". After a section is named,
// its keys are replaced where they stand alone as well, but only those with an underscore:
// "m" is also a unit.
std::string with_names(std::string_view problem);

}  // namespace lm
