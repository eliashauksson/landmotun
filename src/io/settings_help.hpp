#pragma once

// What each setting means, for the app's panel "Help" and at the mouse: every
// config key, and the app's view controls and run settings. A world's tile and the answers to
// the question before a world is replaced have no entry. Plain
// data, here and not in the app so that the tests can read it.
//
// A config key's entry restates the values parse_config (io/config.hpp) accepts.
// tests/test_settings_help.cpp checks that every key has an entry and that
// parse_config agrees with each stated range. Nothing can list the app's own
// controls, so a new one needs an entry here, shown by explain
// (apps/landmotun/help.hpp).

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

struct SettingHelp {
    // A config table, or "view" or "run" for the app's own controls.
    std::string_view section;
    std::string_view key;   // the TOML key, or the control's label in the panel
    std::string_view unit;  // empty if it has none
    AllowedValues allowed;
    std::string_view text;
    std::string_view name = {};  // on screen, where that is not the key
};

// Every entry, in the panel's order within a section.
std::span<const SettingHelp> settings_help();

// The entry for a section and key, or nullptr.
const SettingHelp* find_setting_help(std::string_view section, std::string_view key);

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

}  // namespace lm
