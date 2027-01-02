#include "detail/tile_texels.hpp"

#include <algorithm>

#include "core/parallel.hpp"

namespace lm {

void write_tile(const Tile& tile, std::size_t row_texels, TileTexels::Texel* a,
                TileTexels::Texel* b, float* c) {
    const auto texel = [](double r, double g, double blue, double alpha) {
        return TileTexels::Texel{static_cast<float>(r), static_cast<float>(g),
                                 static_cast<float>(blue), static_cast<float>(alpha)};
    };
    for (std::size_t k = 0; k < tile.vertices.size(); ++k) {
        const TileValues& own = tile.vertices[k].own;
        const TileValues& next = tile.vertices[k].next;
        const std::size_t at = k / tile_side * row_texels + k % tile_side;
        a[at] = texel(own.ground_m, own.level_m, own.water_depth_m, own.sand);
        b[at] = texel(own.slope_x, own.slope_y, next.slope_x, next.slope_y);
        c[at] = static_cast<float>(own.gravel);
    }
}

TileTexels tile_texels(std::vector<DetailFrame::Made>&& tiles) {
    int last_slot = -1;
    for (const DetailFrame::Made& made : tiles) {
        last_slot = std::max(last_slot, made.slot);
    }
    TileTexels texels;
    texels.rows = last_slot < 0 ? 0 : (last_slot / tiles_across + 1) * tile_side;
    const std::size_t count =
        static_cast<std::size_t>(texels.rows) * std::size_t{TileTexels::row_texels};
    texels.a.resize(count);
    texels.b.resize(count);
    texels.c.resize(count);
    parallel_for(tiles.size(), 16, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            const int slot = tiles[k].slot;
            const std::size_t at =
                static_cast<std::size_t>(slot / tiles_across * tile_side) *
                    std::size_t{TileTexels::row_texels} +
                static_cast<std::size_t>(slot % tiles_across * tile_side);
            write_tile(tiles[k].tile, TileTexels::row_texels, &texels.a[at], &texels.b[at],
                       &texels.c[at]);
            tiles[k].tile = Tile();
        }
    });
    tiles.clear();
    return texels;
}

}  // namespace lm
