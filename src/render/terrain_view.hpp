// The 3D view: the map's elevation as a surface, seen by any camera, lit by
// the 2D hillshade's sun and coloured by elevation, slope, sediment and gravel, with the sea and
// lakes at their water surfaces and, if chosen, rivers, against a sky, with distant
// ground fading into haze. Drawn by shaders/terrain.vert and terrain.frag, and sky.vert
// and sky.frag. `landmotun --check-shading` repeats draw()'s set-up (anchor, matrix
// and patches) on the CPU. The ground is drawn in patches that get finer towards the
// eye (core/terrain_lod.hpp), chosen anew in each frame. A patch is only its name:
// the vertex shader works out each vertex from that and its number, and reads the
// elevation, water, sediment and gravel textures that MapRenderer uploaded.
//
// TILES. The patches below level 0 show ground finer than the cells (detail/ground.hpp).
// Each has a tile of vertices, worked out on the CPU and kept on the GPU; which are kept
// and made is FRAME in detail/tile_cache.hpp. They lie in three textures of
// tiles_across x tiles_across tiles, one texel a vertex, with slot s in column
// s % tiles_across and row s / tiles_across:
//   A = (ground, drawn level, water depth, sand) of the tile's OWN
//   B = (OWN's slopes, NEXT's slopes) (detail/tile.hpp)
//   C = OWN's gravel
// A and B are RGBA32F and C is R8: a step of 1/255 in the share moves a colour by under half
// a step of the picture's own. They are made when detail is first drawn or adopted: 147.2 MB.
//
// The rivers come from the map's drainage area and flow textures, its discharge per area,
// whether they are shown and their threshold; what colours the ground, and the layer that
// is read for it, come from the map too.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/source.hpp"
#include "detail/tile_cache.hpp"
#include "detail/tile_texels.hpp"
#include "render/map_view.hpp"
#include "render/shader.hpp"

namespace lm {

// The range of heights the 3D view draws, which its patches and camera limits go by.
HeightRange drawn_heights(const MapRenderer& map, double exaggeration);

// What one draw() did.
struct DrawStats {
    int patches = 0;  // drawn
    DetailStats detail;
    std::size_t tiles_cached = 0;
    // Detail was asked for, but the GPU could not hold the tiles, or the water, the
    // sediment or the gravel that they must meet: the cells alone were drawn.
    bool no_room_on_gpu = false;
    double tiles_ms = 0.0;  // spent on choosing, making and copying them
    std::optional<Look> rivers;  // the look they were drawn in; nothing if they were not
};

// Must be destroyed while its GL context is still current.
class TerrainRenderer {
public:
    // shader_dir holds the terrain and sky shaders. Throws std::runtime_error.
    explicit TerrainRenderer(const std::filesystem::path& shader_dir,
                             int tiles_per_frame = detail_tiles_per_frame);
    ~TerrainRenderer();
    TerrainRenderer(const TerrainRenderer&) = delete;
    TerrainRenderer& operator=(const TerrainRenderer&) = delete;

    // Draws the sky and map's surface over the whole viewport of the current
    // framebuffer, which must have a float depth buffer (SceneTarget or
    // draw_offscreen, render/gl_context.hpp): the depth is reversed (core/math.hpp,
    // NDC), and fixed-point depth would show far ground through near. The sky covers
    // every pixel and the depth is cleared here, so the caller clears nothing.
    // Heights are drawn times exaggeration (> 0), and the eye's height must be such
    // a drawn height (core/view3d.hpp). Leaves the ground's depth in the framebuffer, and
    // OpenGL as end_reversed_depth does. Draws nothing before map shows a map.
    //
    // detail is what the uploaded map's finer ground is made from, or null to draw the
    // cells alone (also drawn alone: DrawStats::no_room_on_gpu). look is how wide the
    // rivers are drawn. ahead is where the eye will be a little later, whose tiles are made with
    // what this view leaves of the frame's (FRAME, 5), or null; it does not change the picture.
    DrawStats draw(const MapRenderer& map, const EyeView& eye, ViewportPx viewport,
                   double exaggeration, const DetailSource* detail, Look look,
                   const EyeView* ahead = nullptr);

    // Sends the tiles made for a map that is not shown yet (FILLED in detail/tile_cache.hpp),
    // in parts like the map itself (SENDING, render/map_view.hpp), beside those being drawn.
    // begin() takes their texels, in slots of a cache of detail_cache_tiles, and drops any that
    // were not adopted; send() copies whole rows of texels, as many as this many bytes hold
    // but at least one, and returns whether all are there. Without room on the GPU for both
    // sets it drops them: adopt() then does nothing, and draw() makes them anew.
    void begin(TileTexels&& tiles);
    bool send(std::size_t most_bytes);
    // Draws from now on with the tiles sent, in place of all those here: filled is the cache
    // whose fill() returned them, and map shows the map they were made for.
    void adopt(const MapRenderer& map, TileCache&& filled);

    // What the last draw() drew.
    std::span<const DetailFrame::Drawn> drawn() const { return drawn_; }

private:
    // A, B and C; 0 until they are made.
    using TileTextures = std::array<unsigned, 3>;

    // Whether the GPU holds the tile textures, which are made here the first time, and
    // the map's water, sediment and gravel, which the tiles must meet.
    bool room_for_tiles(const MapRenderer& map);
    // Whether they are there, now or before. The GPU is not asked again once it has refused.
    static bool make_tile_textures(TileTextures& textures, bool& no_room);
    // Copies a tile to its slot.
    static void upload_tile(const TileTextures& textures, int slot, const Tile& tile);

    ShaderProgram program_;
    ShaderProgram sky_program_;
    unsigned vao_ = 0;
    unsigned index_buffer_ = 0;  // the triangles of one patch
    unsigned patch_buffer_ = 0;  // the patches of the frame
    TileTextures tile_textures_{};
    bool no_room_for_tiles_ = false;
    // Those of the next map.
    TileTextures next_textures_{};
    bool no_room_for_next_ = false;
    TileTexels next_tiles_;
    int next_sent_ = 0;  // rows
    TileCache tiles_;
    std::vector<DetailFrame::Drawn> drawn_;
    std::uint64_t tiles_of_ = 0;  // the map's generation that tiles_ is of
};

}  // namespace lm
