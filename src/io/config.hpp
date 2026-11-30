#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "core/config.hpp"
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
// all (a non-finite number, a seed above 2^63-1) throws
// std::invalid_argument.
std::string format_config(const Config& config, std::string_view header_comment);

}  // namespace lm
