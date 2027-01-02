// The texels of the tiles between the cells (detail/tile_texels.hpp).

#include <cstddef>
#include <map>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "detail/tile_texels.hpp"

namespace {

// A tile whose 14 values are all different, in every vertex and from tile to tile.
lm::Tile numbered_tile(int number) {
    lm::Tile tile;
    for (int k = 0; k < lm::tile_side * lm::tile_side; ++k) {
        double value = 20.0 * (number * lm::tile_side * lm::tile_side + k);
        lm::TileVertex vertex;
        for (lm::TileValues* of : {&vertex.own, &vertex.next}) {
            for (double* one : {&of->ground_m, &of->level_m, &of->water_depth_m, &of->sand,
                                &of->gravel, &of->slope_x, &of->slope_y}) {
                *one = value += 1.0;
            }
        }
        tile.vertices.push_back(vertex);
    }
    return tile;
}

}  // namespace

TEST_CASE("each texel of the tile textures is the vertex of its tile", "[detail][tile]") {
    // The first and last column and the third row, not in order and with gaps.
    const std::vector<int> slots{63, 0, 130, 5};
    std::vector<lm::DetailFrame::Made> made;
    std::map<int, lm::Tile> tile_of;
    for (std::size_t n = 0; n < slots.size(); ++n) {
        made.push_back({.slot = slots[n], .tile = numbered_tile(static_cast<int>(n) + 1)});
        tile_of[slots[n]] = made.back().tile;
    }
    const lm::TileTexels texels = lm::tile_texels(std::move(made));
    REQUIRE(texels.rows == 3 * 33);
    REQUIRE(lm::TileTexels::row_texels == 64 * 33);
    const std::size_t count = std::size_t{3 * 33} * (64 * 33);
    REQUIRE((texels.a.size() == count && texels.b.size() == count && texels.c.size() == count));

    std::size_t wrong = 0;
    for (int y = 0; y < 3 * 33; ++y) {
        for (int x = 0; x < 64 * 33; ++x) {
            const auto found = tile_of.find(y / 33 * 64 + x / 33);
            const lm::TileVertex vertex =
                found == tile_of.end()
                    ? lm::TileVertex()
                    : found->second.vertices[static_cast<std::size_t>(y % 33 * 33 + x % 33)];
            const auto f = [](double value) { return static_cast<float>(value); };
            const auto& [own, next] = vertex;
            const std::size_t at = static_cast<std::size_t>(y * 64 * 33 + x);
            const bool right =
                texels.a[at] == lm::TileTexels::Texel{f(own.ground_m), f(own.level_m),
                                                      f(own.water_depth_m), f(own.sand)} &&
                texels.b[at] == lm::TileTexels::Texel{f(own.slope_x), f(own.slope_y),
                                                      f(next.slope_x), f(next.slope_y)} &&
                texels.c[at] == f(own.gravel);
            wrong += right ? 0 : 1;
        }
    }
    CHECK(wrong == 0);
    CHECK(lm::tile_texels({}).rows == 0);
}
