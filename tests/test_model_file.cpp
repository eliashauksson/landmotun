#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/hash.hpp"
#include "core/math.hpp"
#include "core/model.hpp"
#include "io/model_file.hpp"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using Catch::Matchers::WithinAbs;

namespace {

// Written by hand: a still part of two triangles and one that turns.
const std::string by_hand =
    "landmotun model 1\n"
    "made from 00000000000000ff\n"
    "part body 4 2 still\n"
    "0 0 0 0 0 1 1 0.5 0\n"
    "2 0 0 0 0 1 1 0.5 0\n"
    "2 -3.25 0 0 0.6 0.8 1 0.5 0\n"
    "0 3 0 0 0 1 0 0 0.25\n"
    "0 1 3\n"
    "1 2 3\n"
    "part propeller 3 1 turns 1 2 3 0 -1 0\n"
    "0 0 0 1 0 0 1 1 1\n"
    "0 1 0 1 0 0 1 1 1\n"
    "0 0 1 1 0 0 1 1 1\n"
    "0 1 2\n"
    "end\n";

lm::Model read(const std::string& text) {
    std::istringstream in(text);
    return lm::read_model(in);
}

// by_hand with one thing changed is refused, with these words in the message.
void refused(const std::string& from, const std::string& to, const std::string& message) {
    CAPTURE(from, to);
    std::string text = by_hand;
    const std::size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
    CHECK_THROWS_MATCHES(read(text), std::runtime_error,
                         MessageMatches(ContainsSubstring(message)));
}

std::string bytes_of(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

const std::filesystem::path models = LM_SOURCE_DIR "/models";

lm::vec3 at(const lm::ModelPart& part, std::uint32_t corner) { return part.vertices[corner].at; }

// Each corner has one in its mirror image, of the same colour and lit the same, and there is as much
// skin on both sides.
void same_on_both_sides(const lm::ModelPart& body, double within_m2) {
    int alone = 0;
    for (const lm::ModelVertex& vertex : body.vertices) {
        const auto mirrors = [&](const lm::ModelVertex& other) {
            const lm::vec3 at{-other.at.x, other.at.y, other.at.z};
            const lm::vec3 normal{-other.normal.x, other.normal.y, other.normal.z};
            return lm::length(vertex.at - at) < 2e-4 && vertex.colour == other.colour &&
                   lm::length(vertex.normal - normal) < 0.01;
        };
        alone += std::ranges::any_of(body.vertices, mirrors) ? 0 : 1;
    }
    CHECK(alone == 0);
    // And as much skin between them. Not triangle by triangle: a face with four corners may be
    // cut along the other diagonal.
    double left_m2 = 0.0;
    double right_m2 = 0.0;
    for (const auto& triangle : body.triangles) {
        const lm::vec3 a = at(body, triangle[0]);
        const lm::vec3 b = at(body, triangle[1]);
        const lm::vec3 c = at(body, triangle[2]);
        const double m2 = 0.5 * lm::length(lm::cross(b - a, c - a));
        const double x = a.x + b.x + c.x;
        left_m2 += x < -1e-3 ? m2 : 0.0;
        right_m2 += x > 1e-3 ? m2 : 0.0;
    }
    CHECK(left_m2 > 10.0);
    CHECK_THAT(left_m2, WithinAbs(right_m2, within_m2));
}

}  // namespace

TEST_CASE("a model file is read as written") {
    const lm::Model model = read(by_hand);
    CHECK(model.made_from == 255);
    REQUIRE(model.parts.size() == 2);
    const lm::ModelPart& body = model.parts[0];
    CHECK(body.name == "body");
    CHECK_FALSE(body.turns);
    REQUIRE(body.vertices.size() == 4);
    CHECK(body.vertices[2].at == lm::vec3{2.0, -3.25, 0.0});
    CHECK_THAT(body.vertices[2].normal.y, WithinAbs(0.6, 1e-12));
    CHECK_THAT(body.vertices[2].normal.z, WithinAbs(0.8, 1e-12));
    CHECK(body.vertices[2].colour == lm::Rgb{1.0, 0.5, 0.0});
    CHECK(body.vertices[3].colour == lm::Rgb{0.0, 0.0, 0.25});
    CHECK(body.triangles ==
          std::vector<std::array<std::uint32_t, 3>>{{0, 1, 3}, {1, 2, 3}});
    const lm::ModelPart& propeller = model.parts[1];
    REQUIRE(propeller.turns);
    CHECK(propeller.turns->at == lm::vec3{1.0, 2.0, 3.0});
    CHECK(propeller.turns->way == lm::vec3{0.0, -1.0, 0.0});
    CHECK(propeller.triangles.size() == 1);
}

TEST_CASE("a damaged model file is refused with the line") {
    refused("model 1", "model 2", "line 1: not a landmotun model");
    refused("made from 00000000000000ff", "made from 00ff", "line 2");
    refused("made from 00000000000000ff", "made from 00000000000000fg", "line 2");
    refused("part body 4", "part body 5", "line 8: a corner has nine numbers");
    refused("part body 4", "part body 3", "line 7: a triangle has three corners");
    refused("4 2 still", "4 3 still", "line 10: a triangle has three corners");
    refused("4 2 still", "4 1 still", "line 9: neither a part nor the end");
    refused("4 2 still", "4 0 still", "line 3");
    refused("4 2 still", "4 -2 still", "line 3");
    refused("4 2 still", "4000000000 2 still", "line 3");
    refused("4 2 still", "4 2", "line 3");
    refused("2 -3.25 0", "2 nan 0", "line 6: a number is not finite");
    refused("2 -3.25 0", "2 1e999 0", "line 6");
    refused("2 -3.25 0", "2 -3.25x 0", "line 6");
    refused("2 -3.25 0", "2  0", "line 6");
    refused("0.6 0.8 1", "0.6 0.7 1", "line 6: a direction is not 1 long");
    refused("0 0 0.25", "0 0 1.25", "line 7: a colour");
    refused("1 2 3\npart", "1 2 4\npart", "line 9: a triangle's corner is not there");
    refused("0 -1 0", "0 -2 0", "line 10: a direction");
    refused("0 1 2\nend\n", "0 1 2\n", "line 15: the file ends too early");
    refused("end\n", "end\nmore\n", "line 15: something follows");
    CHECK_THROWS_MATCHES(read("landmotun model 1\nmade from 00000000000000ff\nend\n"),
                         std::runtime_error,
                         MessageMatches(ContainsSubstring("a model without a part")));
    CHECK_THROWS_MATCHES(lm::read_model(models / "no such.model"), std::runtime_error,
                         MessageMatches(ContainsSubstring("no such.model")));
}

TEST_CASE("every model in models/ is up to date, closed and faces outwards") {
    int found = 0;
    for (const auto& entry : std::filesystem::directory_iterator(models)) {
        if (entry.path().extension() != ".model") {
            continue;
        }
        ++found;
        const std::string name = entry.path().stem().string();
        INFO(name << ": if its scripts changed, run tools/model.sh " << name);
        const lm::Model model = lm::read_model(entry.path());
        std::uint64_t scripts = lm::fnv1a64_offset_basis;
        for (const std::string& script : {std::string("make.py"), std::string("shapes.py"),
                                          name + ".py"}) {
            scripts = lm::fnv1a64(bytes_of(models / script), scripts);
        }
        CHECK(model.made_from == scripts);
        for (const lm::ModelPart& part : model.parts) {
            INFO(part.name);
            // Each edge of a closed shape is there as often one way as the other.
            using Corner = std::tuple<double, double, double>;
            std::map<std::pair<Corner, Corner>, int> edges;
            // By corner: another one of the same piece, or itself. A piece is what hangs together.
            std::map<Corner, Corner> joined;
            const auto piece_of = [&](Corner corner) {
                while (joined.try_emplace(corner, corner).first->second != corner) {
                    corner = joined[corner];
                }
                return corner;
            };
            std::map<Corner, double> volumes;
            int inwards = 0;
            for (const auto& triangle : part.triangles) {
                const std::array<lm::vec3, 3> corners{at(part, triangle[0]), at(part, triangle[1]),
                                                      at(part, triangle[2])};
                const lm::vec3 faces =
                    lm::cross(corners[1] - corners[0], corners[2] - corners[0]);
                for (std::size_t c = 0; c < 3; ++c) {
                    const lm::vec3& a = corners[c];
                    const lm::vec3& b = corners[(c + 1) % 3];
                    ++edges[{{a.x, a.y, a.z}, {b.x, b.y, b.z}}];
                    --edges[{{b.x, b.y, b.z}, {a.x, a.y, a.z}}];
                    joined[piece_of({a.x, a.y, a.z})] = piece_of({b.x, b.y, b.z});
                    inwards += lm::dot(part.vertices[triangle[c]].normal, faces) <= 0.0 ? 1 : 0;
                }
            }
            CHECK(std::ranges::all_of(edges, [](const auto& edge) { return edge.second == 0; }));
            for (const auto& triangle : part.triangles) {
                const lm::vec3 a = at(part, triangle[0]);
                volumes[piece_of({a.x, a.y, a.z})] +=
                    lm::dot(a, lm::cross(at(part, triangle[1]), at(part, triangle[2]))) / 6.0;
            }
            for (const auto& [corner, volume] : volumes) {
                INFO("the piece with the corner " << std::get<0>(corner) << " "
                                                  << std::get<1>(corner) << " "
                                                  << std::get<2>(corner));
                CHECK(volume > 0.0);
            }
            CHECK(inwards == 0);
        }
    }
    CHECK(found > 0);
}

TEST_CASE("the small plane is 11 m wide, 8.3 m long and the same on both sides") {
    const lm::Model plane = lm::read_model(models / "plane.model");
    REQUIRE(plane.parts.size() == 2);
    const lm::ModelPart& body = plane.parts[0];
    const lm::ModelPart& propeller = plane.parts[1];
    REQUIRE(propeller.name == "propeller");
    REQUIRE(propeller.turns);
    CHECK(propeller.turns->way == lm::vec3{0.0, 1.0, 0.0});

    double widest = 0.0;
    double nose = 0.0;
    double tail = 0.0;
    for (const lm::ModelPart& part : plane.parts) {
        for (const lm::ModelVertex& vertex : part.vertices) {
            widest = std::max(widest, std::abs(vertex.at.x));
            nose = std::max(nose, vertex.at.y);
            tail = std::min(tail, vertex.at.y);
        }
    }
    CHECK(2.0 * widest == 11.0);
    CHECK_THAT(nose - tail, WithinAbs(8.3, 1e-9));
    same_on_both_sides(body, 0.05);
    CHECK(body.vertices.size() > 500);
}

TEST_CASE("the jet is 10 m wide, 15 m long and the same on both sides, and nothing on it turns") {
    const lm::Model jet = lm::read_model(models / "jet.model");
    REQUIRE(jet.parts.size() == 1);
    const lm::ModelPart& body = jet.parts[0];
    CHECK_FALSE(body.turns);
    double widest = 0.0;
    double nose = 0.0;
    double tail = 0.0;
    for (const lm::ModelVertex& vertex : body.vertices) {
        widest = std::max(widest, std::abs(vertex.at.x));
        nose = std::max(nose, vertex.at.y);
        tail = std::min(tail, vertex.at.y);
    }
    // An F-16 is 9.8 m wide and 14.8 m long (af.mil).
    CHECK_THAT(2.0 * widest, WithinAbs(10.0, 0.05));
    CHECK_THAT(nose - tail, WithinAbs(15.0, 0.1));
    // Its fin and its nozzle are cut otherwise on the two sides, which makes 0.11 m2. The smallest
    // piece that is there twice, the rail at a wing's tip, has 1.3 m2.
    same_on_both_sides(body, 0.3);
}
