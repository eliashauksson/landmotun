#pragma once

// Turns map fields into image files: the 16-bit heightmap and the 8-bit
// preview PNGs. All images are north-up (top row = j = ny - 1).
//
// Every function throws std::invalid_argument for an empty field or a value
// that is not finite. The writers throw std::runtime_error if a file cannot
// be written.

#include <cstdint>
#include <filesystem>
#include <vector>

#include "core/field2d.hpp"

namespace lm {

// A field reduced to 16 bits: value ~= offset + scale * code.
struct Quantised16 {
    Field2D<std::uint16_t> codes;
    double scale = 1.0;
    double offset = 0.0;
};

// The field's minimum maps to code 0 and its maximum to 65535, so the error is
// at most scale / 2. A flat field gets scale 1 and all codes 0.
Quantised16 quantise16(const Field2D<double>& field);

// quantise16, then write_pgm16 (io/pgm16.hpp), which adds the .toml sidecar.
void write_height_pgm(const std::filesystem::path& pgm_path, const Field2D<double>& z);

// One grey byte per pixel, north-up: 0 -> black, 1 -> white. Values outside
// [0, 1] are clamped.
std::vector<std::uint8_t> grey_pixels(const Field2D<double>& values);

// Three bytes (RGB) per pixel, north-up: a colour ramp from the field's lowest
// to its highest elevation, multiplied by shade (clamped to [0, 1]). A flat
// field takes the lowest colour. shade must have the same size as z.
// The colours are relative to this field's range; they say nothing about sea
// level.
std::vector<std::uint8_t> colour_pixels(const Field2D<double>& z, const Field2D<double>& shade);

void write_grey_png(const std::filesystem::path& path, const Field2D<double>& values);
void write_colour_png(const std::filesystem::path& path, const Field2D<double>& z,
                      const Field2D<double>& shade);

}  // namespace lm
