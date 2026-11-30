#pragma once

// Formatting of single TOML values, for the files we write (PGM sidecars and
// resolved configs).

#include <string>
#include <string_view>

namespace lm {

// Formats a finite double as a TOML float that reads back to the same value:
// shortest round-trip digits, with ".0" added when the result would otherwise
// read as a TOML integer ("1" -> "1.0"; "1e+20" stays as it is).
// Throws std::invalid_argument for NaN or infinity.
std::string toml_float(double v);

// Formats text as a TOML basic string, quotes included. Backslash, quote and
// control characters are escaped. The text must be valid UTF-8.
std::string toml_string(std::string_view s);

}  // namespace lm
