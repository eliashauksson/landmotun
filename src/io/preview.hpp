#pragma once

// Turns map fields into image files: the 16-bit heightmap and the 8-bit
// preview PNGs. All images are north-up (top row = j = ny - 1).
//
// Every function throws std::invalid_argument for an empty field or a value
// that is not finite. The writers throw std::runtime_error if a file cannot
// be written.

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>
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

// The colour of low (t = 0) to high ground (t = 1) on height_ramp (core/colour_scales.hpp),
// RGB each in [0, 1]; t is clamped. The shaders repeat it.
std::array<double, 3> ramp_colour(double t);

// Three bytes (RGB) per pixel, north-up: a colour ramp from the field's lowest
// to its highest elevation, multiplied by shade (clamped to [0, 1]). A flat
// field takes the lowest colour. shade must have the same size as z.
// The colours are relative to this field's range; they say nothing about sea
// level.
std::vector<std::uint8_t> colour_pixels(const Field2D<double>& z, const Field2D<double>& shade);

void write_grey_png(const std::filesystem::path& path, const Field2D<double>& values);
void write_colour_png(const std::filesystem::path& path, const Field2D<double>& z,
                      const Field2D<double>& shade);

// Creates dir if needed and writes ground.pgm (+ ground.toml) from ground, hillshade.png
// from shade and colour.png from both. Returns the paths written, in that order.
std::vector<std::filesystem::path> write_pictures(const std::filesystem::path& dir,
                                                  const Field2D<double>& ground,
                                                  const Field2D<double>& shade);

// The exported files of a map, shared by `lmcli generate` and the app: creates
// dir if needed and writes ground.pgm (+ ground.toml) from ground (bedrock plus
// sediment), hillshade.png from shade, colour.png from both, config_text as
// config.toml and, if any sediment is not 0, sediment.pgm (+ sediment.toml) with
// its thickness. Existing files are overwritten; without sediment, a
// sediment.pgm and sediment.toml left in dir by an earlier export are removed,
// so that they are not taken for this map's. A bedrock.pgm from before the file
// was renamed ground.pgm is left alone. Returns the paths written, in that
// order. shade is a parameter because lm_io does not link lm_sim, where
// hillshade() is.
//
// The fields are checked before anything is created. A write that fails part
// way leaves the files written so far.
std::vector<std::filesystem::path> write_exports(const std::filesystem::path& dir,
                                                 const Field2D<double>& ground,
                                                 const Field2D<double>& sediment,
                                                 const Field2D<double>& shade,
                                                 std::string_view config_text);

}  // namespace lm
