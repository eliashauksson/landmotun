#include "io/pgm16.hpp"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "core/version.hpp"
#include "io/toml_write.hpp"

namespace lm {

namespace {

void write_file(const std::filesystem::path& path, std::string_view bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("write_pgm16: cannot open " + path.string() + " for writing");
    }
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) {
        throw std::runtime_error("write_pgm16: error writing " + path.string());
    }
}

}  // namespace

std::filesystem::path pgm16_sidecar_path(const std::filesystem::path& pgm_path) {
    std::filesystem::path p = pgm_path;
    p.replace_extension(".toml");
    return p;
}

void write_pgm16(const std::filesystem::path& pgm_path, const Field2D<std::uint16_t>& codes,
                 double scale, double offset) {
    if (!std::isfinite(scale) || scale == 0.0) {
        throw std::invalid_argument("write_pgm16: scale must be finite and non-zero");
    }
    if (!std::isfinite(offset)) {
        throw std::invalid_argument("write_pgm16: offset must be finite");
    }
    if (codes.empty()) {
        throw std::invalid_argument("write_pgm16: field is empty");
    }

    const int nx = codes.nx();
    const int ny = codes.ny();

    // --- PGM ----------------------------------------------------------------
    // Exactly one whitespace byte after maxval, then raw samples.
    std::string pgm = "P5\n" + std::to_string(nx) + " " + std::to_string(ny) + "\n65535\n";
    const std::size_t header_size = pgm.size();
    pgm.resize(header_size + 2 * codes.size());

    std::size_t pos = header_size;
    for (int j = ny - 1; j >= 0; --j) {  // north-up: top row is j = ny - 1
        for (int i = 0; i < nx; ++i) {
            const std::uint16_t v = codes(i, j);
            pgm[pos++] = static_cast<char>(v >> 8);    // most significant byte first
            pgm[pos++] = static_cast<char>(v & 0xFFu);
        }
    }

    // --- Sidecar ------------------------------------------------------------
    const std::string file_name = pgm_path.filename().string();
    std::string toml;
    toml += "# Sidecar for " + file_name + ", written by " + version_string() + "\n";
    toml += "# value = offset + scale * code\n";
    toml += "[pgm16]\n";
    toml += "file = " + toml_string(file_name) + "\n";
    toml += "nx = " + std::to_string(nx) + "\n";
    toml += "ny = " + std::to_string(ny) + "\n";
    toml += "scale = " + toml_float(scale) + "\n";
    toml += "offset = " + toml_float(offset) + "\n";
    toml += "dx_m = " + toml_float(codes.dx()) + "\n";
    toml += "origin_x_m = " + toml_float(codes.origin_x()) + "\n";
    toml += "origin_y_m = " + toml_float(codes.origin_y()) + "\n";
    toml += "row_order = \"north_up\"\n";

    write_file(pgm_path, pgm);
    write_file(pgm16_sidecar_path(pgm_path), toml);
}

}  // namespace lm
