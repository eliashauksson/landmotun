#include "io/screenshot.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <stdexcept>

namespace lm {

std::vector<std::uint8_t> flip_rows(std::span<const std::uint8_t> pixels, int width, int height,
                                    int channels) {
    if (width < 1 || height < 1 || channels < 1) {
        throw std::invalid_argument("flip_rows: sizes must be at least 1");
    }
    const std::size_t row_bytes =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);
    if (pixels.size() != row_bytes * static_cast<std::size_t>(height)) {
        throw std::invalid_argument("flip_rows: the buffer does not match the sizes");
    }
    std::vector<std::uint8_t> flipped(pixels.size());
    for (std::size_t row = 0; row < static_cast<std::size_t>(height); ++row) {
        const auto from = pixels.subspan(row * row_bytes, row_bytes);
        const std::size_t to = (static_cast<std::size_t>(height) - 1 - row) * row_bytes;
        std::copy(from.begin(), from.end(), flipped.begin() + static_cast<std::ptrdiff_t>(to));
    }
    return flipped;
}

std::string screenshot_file_name(const std::tm& local_time, bool is_3d, double exaggeration,
                                 bool scenic_rivers) {
    char time[32];
    if (std::strftime(time, sizeof time, "%Y%m%d-%H%M%S", &local_time) == 0) {
        throw std::invalid_argument("screenshot_file_name: the time cannot be formatted");
    }
    std::string name = std::string("landmotun-") + time;
    if (is_3d) {
        name += "-3d";
        if (exaggeration != 1.0) {
            char scale[32];
            std::snprintf(scale, sizeof scale, "-ve%.1f", exaggeration);
            name += scale;
        }
        if (scenic_rivers) {
            name += "-scenic";
        }
    }
    return name + ".png";
}

std::filesystem::path unused_path(const std::filesystem::path& folder, std::string_view name) {
    const std::filesystem::path file(name);
    return unused_path(folder, file.stem().string(), file.extension().string());
}

std::filesystem::path unused_path(const std::filesystem::path& folder, std::string_view stem,
                                  std::string_view extension) {
    const auto file = [&](const std::string& number) {
        return folder / (std::string(stem) + number + std::string(extension));
    };
    std::filesystem::path path = file("");
    for (int number = 2; std::filesystem::exists(path); ++number) {
        path = file("-" + std::to_string(number));
    }
    return path;
}

}  // namespace lm
