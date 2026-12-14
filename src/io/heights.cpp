#include "io/heights.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>

namespace lm {

static_assert(std::endian::native == std::endian::little, "heights files are raw doubles");

void read_heights(const std::filesystem::path& path, Field2D<double>& heights) {
    const std::string name = path.string();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("read_heights: cannot open " + name);
    }
    const std::uintmax_t expected = heights.size() * sizeof(double);
    const std::uintmax_t size = std::filesystem::file_size(path);
    if (size != expected) {
        throw std::runtime_error("read_heights: " + name + " has " + std::to_string(size) +
                                 " bytes, but a " + std::to_string(heights.nx()) + " x " +
                                 std::to_string(heights.ny()) + " grid needs " +
                                 std::to_string(expected));
    }
    const std::span<double> cells = heights.values();
    in.read(reinterpret_cast<char*>(cells.data()), static_cast<std::streamsize>(expected));
    if (!in) {
        throw std::runtime_error("read_heights: error reading " + name);
    }
    for (const double value : cells) {
        if (!std::isfinite(value)) {
            throw std::runtime_error("read_heights: " + name + " holds a value that is not finite");
        }
    }
}

void write_heights(const std::filesystem::path& path, const Field2D<double>& heights) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const std::span<const double> cells = heights.values();
    out.write(reinterpret_cast<const char*>(cells.data()),
              static_cast<std::streamsize>(cells.size_bytes()));
    out.close();
    if (!out) {
        throw std::runtime_error("write_heights: cannot write " + path.string());
    }
}

}  // namespace lm
