#include "io/toml_write.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace lm {

std::string toml_float(double v) {
    if (!std::isfinite(v)) {
        throw std::invalid_argument("toml_float: value must be finite");
    }
    // Shortest representation that reads back to exactly v.
    std::array<char, 32> buf{};
    const auto [end, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), v);
    if (ec != std::errc{}) {
        throw std::runtime_error("toml_float: formatting failed");
    }
    std::string s(buf.data(), end);
    // "1" or "-0" would read as TOML integers. Exponent forms ("1e+20") are
    // already floats and must not get a suffix ("1e+20.0" is invalid).
    if (s.find_first_of(".e") == std::string::npos) {
        s += ".0";
    }
    return s;
}

std::string toml_string(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (u < 0x20 || u == 0x7f) {
            std::array<char, 8> buf{};
            std::snprintf(buf.data(), buf.size(), "\\u%04x", static_cast<unsigned>(u));
            out += buf.data();
        } else {
            out += c;
        }
    }
    out += '"';
    return out;
}

}  // namespace lm
