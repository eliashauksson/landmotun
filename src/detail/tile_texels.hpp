#pragma once

// What the graphics card gets of the tiles between the cells: the values of the three
// textures that TILES in render/terrain_view.hpp describes, as 32-bit floats.

#include <array>
#include <cstddef>
#include <vector>

#include "core/terrain_lod.hpp"
#include "detail/tile.hpp"
#include "detail/tile_cache.hpp"

namespace lm {

inline constexpr int tiles_across = 64;             // in a texture
inline constexpr int tile_side = patch_quads + 1;  // texels, one per vertex

// The lowest rows of the three textures, as many as hold all the tiles given. Zeros in
// slots without a tile.
struct TileTexels {
    using Texel = std::array<float, 4>;
    static constexpr int row_texels = tiles_across * tile_side;
    static constexpr std::size_t row_bytes =
        row_texels * (2 * sizeof(Texel) + sizeof(float));

    int rows = 0;
    std::vector<Texel> a;
    std::vector<Texel> b;
    std::vector<float> c;
};

// Writes the texels of one tile, the south-west one to each pointer. A row lies row_texels
// after the one before.
void write_tile(const Tile& tile, std::size_t row_texels, TileTexels::Texel* a,
                TileTexels::Texel* b, float* c);

// The tiles in their slots. Frees each tile once it is written.
TileTexels tile_texels(std::vector<DetailFrame::Made>&& tiles);

}  // namespace lm
