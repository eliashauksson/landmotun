// Constants that the shaders repeat from the C++, read from the shaders' text.
// The formulas that exist twice (lighting normal, water levels, river coverage,
// mesh vertices, haze) are not covered: nothing here runs a shader.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "core/view3d.hpp"
#include "io/preview.hpp"

namespace {

std::string shader_text(const std::string& name) {
    const std::string path = LM_SOURCE_DIR "/shaders/" + name;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read " + path);
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return std::regex_replace(text, std::regex("//[^\n]*"), "");  // without comments
}

// What follows "const <type> <name> = " up to the semicolon.
std::string constant_text(const std::string& shader, const std::string& name) {
    const std::regex declaration("const\\s+\\w+\\s+" + name + "(\\[\\d+\\])?\\s*=([^;]*);");
    std::smatch found;
    if (!std::regex_search(shader, found, declaration)) {
        throw std::runtime_error("no constant " + name + " in the shader");
    }
    return found[2].str();
}

std::string without_spaces(const std::string& text) {
    return std::regex_replace(text, std::regex("\\s"), "");
}

// A constant that is a single number, with or without GLSL's u suffix.
double constant(const std::string& shader, const std::string& name) {
    const std::string text = without_spaces(constant_text(shader, name));
    std::size_t used = 0;
    const double value = std::stod(text, &used);
    if (text.substr(used) != "" && text.substr(used) != "u") {
        throw std::runtime_error(name + " in the shader is not a single number: " + text);
    }
    return value;
}

// The arguments of every "<type>(a, b[, c])" in the text.
std::vector<std::vector<double>> vectors(const std::string& text, const std::string& type) {
    const std::regex vector(type + "\\(([^()]*)\\)");
    const std::regex number("-?[0-9.]+");
    std::vector<std::vector<double>> result;
    for (std::sregex_iterator v(text.begin(), text.end(), vector), end; v != end; ++v) {
        const std::string arguments = (*v)[1].str();
        std::vector<double>& values = result.emplace_back();
        for (std::sregex_iterator n(arguments.begin(), arguments.end(), number); n != end; ++n) {
            values.push_back(std::stod(n->str()));
        }
    }
    return result;
}

}  // namespace

TEST_CASE("the shaders' colour ramp is the preview's") {
    // Heights 0 to 5 under full light hit the six stops of the CPU's ramp.
    lm::Field2D<double> z(6, 1, 1.0);
    for (int i = 0; i < 6; ++i) {
        z(i, 0) = i;
    }
    const lm::Field2D<double> full_light(6, 1, 1.0, 0.0, 0.0, 1.0);
    const std::vector<std::uint8_t> cpu = lm::colour_pixels(z, full_light);

    for (const char* name : {"map.frag", "terrain.frag"}) {
        INFO(name);
        const auto stops = vectors(constant_text(shader_text(name), "ramp"), "vec3");
        REQUIRE(stops.size() == 6);
        for (std::size_t stop = 0; stop < stops.size(); ++stop) {
            REQUIRE(stops[stop].size() == 3);
            for (std::size_t channel = 0; channel < 3; ++channel) {
                INFO("stop " << stop << ", channel " << channel);
                CHECK(static_cast<int>(std::lround(stops[stop][channel] * 255.0)) ==
                      static_cast<int>(cpu[3 * stop + channel]));
            }
        }
    }
}

TEST_CASE("the terrain shader's river constants and direction codes are the C++ ones") {
    const std::string shader = shader_text("terrain.frag");
    CHECK(constant(shader, "river_source_bit") == lm::river_source_bit);
    CHECK(constant(shader, "river_half_width_cells") == lm::river_half_width_cells);
    CHECK(constant(shader, "river_min_half_width_px") == lm::river_min_half_width_px);
    CHECK(constant(shader, "river_max_reach_cells") == lm::river_max_reach_cells);
    // Derived from the three above, so the shader must write it the same way.
    CHECK(without_spaces(constant_text(shader, "river_max_cells_per_pixel")) ==
          "river_max_reach_cells/(river_min_half_width_px+0.5)");
    CHECK(lm::river_max_cells_per_pixel ==
          lm::river_max_reach_cells / (lm::river_min_half_width_px + 0.5));

    const auto mask = static_cast<unsigned>(constant(shader, "river_direction_mask"));
    const auto offsets = vectors(constant_text(shader, "river_offsets"), "ivec2");
    REQUIRE(offsets.size() == 9);
    // On dry ground every neighbour is the end of a segment, and no segment
    // starts on a cell that is its own receiver.
    for (int dj = -1; dj <= 1; ++dj) {
        for (int di = -1; di <= 1; ++di) {
            INFO("step (" << di << ", " << dj << ")");
            const unsigned link = lm::river_link_byte(di, dj, 0.0, 0.0);
            REQUIRE((link & mask) < offsets.size());
            CHECK(offsets[link & mask] ==
                  std::vector<double>{static_cast<double>(di), static_cast<double>(dj)});
            CHECK(((link & static_cast<unsigned>(lm::river_source_bit)) != 0) ==
                  (di != 0 || dj != 0));
        }
    }
}
