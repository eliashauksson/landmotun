#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

namespace lm {

// Writes an 8-bit PNG.
//
// pixels: width * height * channels bytes, rows from top to bottom, channels
// interleaved. channels: 1 = grey, 2 = grey + alpha, 3 = RGB, 4 = RGBA.
//
// Images are raw buffers, not Field2D: the caller decides orientation. Map
// images in this project are drawn north-up (top row = j = ny - 1).
//
// Throws std::invalid_argument for bad dimensions or a wrong buffer size, and
// std::runtime_error if encoding or writing the file fails.
void write_png8(const std::filesystem::path& path, int width, int height, int channels,
                std::span<const std::uint8_t> pixels);

}  // namespace lm
