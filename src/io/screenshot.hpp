// The parts of a screenshot that need no GL: row order, size and file names. The app
// reads the pixels (render/gl_context.hpp) and writes them with write_png8
// (io/png.hpp).
#pragma once

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lm {

// The same image with its rows in the opposite order, for turning glReadPixels'
// bottom row first into write_png8's top row first. pixels is width * height *
// channels bytes. Throws std::invalid_argument for sizes below 1 or a buffer of
// another size.
std::vector<std::uint8_t> flip_rows(std::span<const std::uint8_t> pixels, int width, int height,
                                    int channels);

// An RGB image made smaller: each pixel is the mean, rounded, of by x by pixels, which smooths the
// edges of what was drawn larger. Both sizes must be multiples of by. Throws
// std::invalid_argument for other sizes or a buffer of another size.
std::vector<std::uint8_t> shrunk(std::span<const std::uint8_t> rgb, int width, int height, int by);

// "landmotun-20261130-153012.png" for the 2D map. The 3D view adds "-3d", and
// "-ve5.0" (the vertical exaggeration) when it is not 1 and "-scenic" when rivers are
// drawn wider than they are, because the on-screen notice is not in the picture.
std::string screenshot_file_name(const std::tm& local_time, bool is_3d, double exaggeration,
                                 bool scenic_rivers);

// folder / name, or if something is already there, the first free one of
// folder / name with "-2", "-3", ... before the extension.
std::filesystem::path unused_path(const std::filesystem::path& folder, std::string_view name);
// The same for a stem that may have a point in it and for files that share it: the path with the
// first extension, where none of the extensions is taken.
std::filesystem::path unused_path(const std::filesystem::path& folder, std::string_view stem,
                                  std::initializer_list<std::string_view> extensions);

}  // namespace lm
