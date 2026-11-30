#include "io/png.hpp"

#include <climits>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <stb_image_write.h>

namespace lm {

namespace {

// stb hands us the encoded PNG in pieces; collect them in memory.
void append_bytes(void* context, void* data, int size) {
    auto* out = static_cast<std::vector<std::uint8_t>*>(context);
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    out->insert(out->end(), bytes, bytes + size);
}

}  // namespace

void write_png8(const std::filesystem::path& path, int width, int height, int channels,
                std::span<const std::uint8_t> pixels) {
    if (width <= 0 || height <= 0) {
        throw std::invalid_argument("write_png8: width and height must be positive, got " +
                                    std::to_string(width) + " x " + std::to_string(height));
    }
    if (channels < 1 || channels > 4) {
        throw std::invalid_argument("write_png8: channels must be 1-4, got " +
                                    std::to_string(channels));
    }

    // stb sizes its buffers with int: the filtered image is (row + 1 filter
    // byte) * height. Keep that within int so stb cannot overflow.
    const auto row_bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);
    const auto h = static_cast<std::size_t>(height);
    if ((row_bytes + 1) > static_cast<std::size_t>(INT_MAX) / h) {
        throw std::invalid_argument("write_png8: image too large for the PNG encoder");
    }
    if (pixels.size() != row_bytes * h) {
        throw std::invalid_argument("write_png8: expected " + std::to_string(row_bytes * h) +
                                    " bytes of pixels, got " + std::to_string(pixels.size()));
    }

    std::vector<std::uint8_t> png;
    const int ok = stbi_write_png_to_func(append_bytes, &png, width, height, channels,
                                          pixels.data(), static_cast<std::ptrdiff_t>(row_bytes));
    if (ok == 0) {
        throw std::runtime_error("write_png8: PNG encoding failed for " + path.string());
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("write_png8: cannot open " + path.string() + " for writing");
    }
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    out.close();
    if (!out) {
        throw std::runtime_error("write_png8: error writing " + path.string());
    }
}

}  // namespace lm
