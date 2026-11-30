#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "core/field2d.hpp"

namespace lm {

// Writes a 16-bit greyscale PGM and a TOML sidecar.
//
// The PGM follows the Netpbm spec: "P5\n<nx> <ny>\n65535\n", then nx * ny
// samples of 2 bytes each, most significant byte first (big-endian).
//
// Rows are written north-up: the first image row is j = ny - 1, the last is
// j = 0. Within a row, i runs west to east. So pixel (column c, row r) of the
// image is field cell (i = c, j = ny - 1 - r).
//
// A sample's physical value is  value = offset + scale * code.
// scale, offset and the grid geometry go in the sidecar: the same path with
// the extension replaced by ".toml" (pattern.pgm -> pattern.toml).
//
// Throws std::invalid_argument if scale or offset is not finite or scale is
// zero, and std::runtime_error if a file cannot be written.
void write_pgm16(const std::filesystem::path& pgm_path, const Field2D<std::uint16_t>& codes,
                 double scale, double offset);

// Path of the sidecar that write_pgm16 writes next to pgm_path.
std::filesystem::path pgm16_sidecar_path(const std::filesystem::path& pgm_path);

// Formats a finite double as a TOML float that reads back to the same value:
// shortest round-trip digits, with ".0" added when the result would otherwise
// read as a TOML integer ("1" -> "1.0"; "1e+20" stays as it is).
// Throws std::invalid_argument for NaN or infinity.
std::string toml_float(double v);

}  // namespace lm
