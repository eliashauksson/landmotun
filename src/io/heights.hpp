#pragma once

// A bare height grid: from outside, such as real land resampled by
// tools/python/compare_real_land.py (`lmcli route --heights`), or written for a script
// (`lmcli tile`).
//
// FILE FORMAT. nx * ny little-endian IEEE float64 values in metres and nothing
// else: no header, so the grid is the reader's to know. Value j * nx + i is cell
// (i, j) (core/field2d.hpp), so the southern row comes first, west to east.

#include <filesystem>

#include "core/field2d.hpp"

namespace lm {

// Fills every cell of `heights` from the file. Throws std::runtime_error if the
// file cannot be read, if its size is not that of the grid, or if a value is not
// finite.
void read_heights(const std::filesystem::path& path, Field2D<double>& heights);

// Writes every cell, replacing the file if there is one. Throws std::runtime_error if
// it cannot be written.
void write_heights(const std::filesystem::path& path, const Field2D<double>& heights);

}  // namespace lm
