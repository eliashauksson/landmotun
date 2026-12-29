#include "io/model_file.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lm {
namespace {

// So that a damaged count is refused and not reserved.
constexpr std::uint32_t most_of_a_part = 1'000'000;

class Lines {
public:
    explicit Lines(std::istream& in) : in_(in) {}

    [[noreturn]] void fail(const std::string& what) const {
        throw std::runtime_error("line " + std::to_string(number_) + ": " + what);
    }
    // The words of the next line.
    const std::vector<std::string_view>& next() {
        ++number_;
        if (!std::getline(in_, line_)) {
            fail("the file ends too early");
        }
        words_.clear();
        std::string_view rest = line_;
        for (std::size_t space = 0; space != std::string_view::npos;) {
            space = rest.find(' ');
            words_.push_back(rest.substr(0, space));
            rest.remove_prefix(space == std::string_view::npos ? rest.size() : space + 1);
        }
        return words_;
    }
    template <typename T, typename... Base>
    T number(std::string_view word, Base... base) const {
        T value{};
        const char* const end = word.data() + word.size();
        const auto [stop, error] = std::from_chars(word.data(), end, value, base...);
        if (error != std::errc{} || stop != end) {
            fail("\"" + std::string(word) + "\" is not a number that can stand here");
        }
        return value;
    }
    vec3 vector(std::size_t first) const {
        const auto coordinate = [&](std::size_t k) {
            const auto value = number<double>(words_[first + k]);
            if (!std::isfinite(value)) {
                fail("a number is not finite");
            }
            return value;
        };
        return {coordinate(0), coordinate(1), coordinate(2)};
    }
    vec3 direction(std::size_t first) const {
        const vec3 v = vector(first);
        if (std::abs(length(v) - 1.0) > 1e-3) {
            fail("a direction is not 1 long");
        }
        return normalize(v);
    }

private:
    std::istream& in_;
    std::string line_;
    std::vector<std::string_view> words_;  // of line_
    int number_ = 0;
};

ModelVertex read_vertex(Lines& lines) {
    if (lines.next().size() != 9) {
        lines.fail("a corner has nine numbers");
    }
    const vec3 colour = lines.vector(6);
    ModelVertex vertex{.at = lines.vector(0),
                       .normal = lines.direction(3),
                       .colour = {colour.x, colour.y, colour.z}};
    if (std::ranges::any_of(vertex.colour, [](double c) { return c < 0.0 || c > 1.0; })) {
        lines.fail("a colour is not from 0 to 1");
    }
    return vertex;
}

// words are those of the part's first line.
ModelPart read_part(Lines& lines, const std::vector<std::string_view>& words) {
    const bool still = words.size() == 5 && words[4] == "still";
    if (words[0] != "part" || !(still || (words.size() == 11 && words[4] == "turns"))) {
        lines.fail("neither a part nor the end");
    }
    ModelPart part;
    part.name = words[1];
    const auto corners = lines.number<std::uint32_t>(words[2]);
    const auto triangles = lines.number<std::uint32_t>(words[3]);
    if (corners == 0 || triangles == 0 || corners > most_of_a_part || triangles > most_of_a_part) {
        lines.fail("a part with no corners or triangles, or too many");
    }
    if (!still) {
        part.turns = ModelAxis{.at = lines.vector(5), .way = lines.direction(8)};
    }
    for (std::uint32_t k = 0; k < corners; ++k) {
        part.vertices.push_back(read_vertex(lines));
    }
    for (std::uint32_t k = 0; k < triangles; ++k) {
        const auto& numbers = lines.next();
        if (numbers.size() != 3) {
            lines.fail("a triangle has three corners");
        }
        auto& triangle = part.triangles.emplace_back();
        for (std::size_t c = 0; c < 3; ++c) {
            triangle[c] = lines.number<std::uint32_t>(numbers[c]);
            if (triangle[c] >= corners) {
                lines.fail("a triangle's corner is not there");
            }
        }
    }
    return part;
}

}  // namespace

Model read_model(std::istream& in) {
    Lines lines(in);
    if (lines.next() != std::vector<std::string_view>{"landmotun", "model", "1"}) {
        lines.fail("not a landmotun model of version 1");
    }
    Model model;
    const auto& made = lines.next();
    if (made.size() != 3 || made[0] != "made" || made[1] != "from" || made[2].size() != 16) {
        lines.fail("what the model was made from is missing");
    }
    model.made_from = lines.number<std::uint64_t>(made[2], 16);
    for (;;) {
        const auto& words = lines.next();
        if (words.size() == 1 && words[0] == "end") {
            break;
        }
        model.parts.push_back(read_part(lines, words));
    }
    if (model.parts.empty()) {
        lines.fail("a model without a part");
    }
    if (in.peek() != std::istream::traits_type::eof()) {
        lines.fail("something follows the end");
    }
    return model;
}

Model read_model(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read the model " + path.string());
    }
    try {
        return read_model(in);
    } catch (const std::runtime_error& error) {
        throw std::runtime_error("the model " + path.string() + ", " + error.what());
    }
}

}  // namespace lm
