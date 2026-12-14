#pragma once

// Which tiles are kept, which are made in a frame, and how fine the ground is then drawn.
// No GL: the renderer (render/terrain_view.hpp) keeps the tiles' values on the GPU, each
// in the slot given here.
//
// FRAME. The WANTED patches are those of the choice (core/terrain_lod.hpp, CHOICE) with
// the floor at FINEST = detail_finest_level(dx) that may be in view: below level 0 by
// tile_level_bound, cached or not. The NEEDED tiles are those of the wanted patches below
// level 0, and of every square above one of them that is below level 0 too: what is drawn
// in place of a tile that is missing. Each frame
//   1. finds both;
//   2. holds the needed tiles that are there: none is dropped in this frame. Their order is
//      level -1 first, then -2 and so on, and within a level those of the nearest wanted
//      patches first. If more are needed than the cache holds, it holds only as many of the
//      first as it has slots; the others may be dropped for those, and stay missing;
//   3. makes needed tiles that are missing, in that order. So a tile is made only when the
//      one above it is there;
//   4. gives what is left of its count to the same for a view margin_widening times as wide
//      and as high, so that a short turn of the camera finds its tiles ready. It takes the
//      place only of tiles that this frame has no use for;
//   5. draws the wanted patches if no needed tile is missing. Else it draws choose_ready
//      (HELD BACK) with the same floor, where a square is ready unless it is needed and
//      missing. So a missing tile makes its own place coarser, and at most the squares
//      beside its parent (LOCAL).
// It makes at most tiles_per_frame tiles. Without a source there are no tiles, and the
// cells alone are drawn. A view is SETTLED when no needed tile is missing. It is then drawn
// without any COARSER bit: every vertex that one would force has slid fully by its distance
// already (NO CRACKS).
//
// A tile goes to a free slot, or takes the place of the one unused longest.
//
// Of the patches to draw, those whose own range of levels is out of view are left out. They
// are still needed: were they not, one could be dropped, and be missing in the next frame,
// since only its bound is known then. A patch that has no tile and needs none is left out
// too: no wanted patch is inside it, so it is not in the picture.

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/math.hpp"
#include "core/terrain_lod.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"

namespace lm {

inline constexpr int detail_cache_tiles = 4096;
// The user's choice, at some 10 ms a frame while tiles are missing
// (docs/plans/s46a-plan.md, Execute notes).
inline constexpr int detail_tiles_per_frame = 48;
inline constexpr double margin_widening = 1.25;

// The picture a frame is for.
struct DetailView {
    LodView lod;  // its floor is not read
    MapExtent map;
    HeightRange elevations;  // of the map's ground, true metres
    double exaggeration = 1.0;
    mat4 view_projection;  // takes positions relative to anchor (core/view3d.hpp)
    vec3 anchor;
};

struct DetailFrame {
    struct Drawn {
        PatchId patch;
        int slot = -1;    // of its tile; -1 from level 0 up
        int coarser = 0;  // COARSER, core/terrain_lod.hpp
    };
    struct Made {
        int slot = 0;
        Tile tile;
    };
    std::vector<Drawn> patches;  // in view, the nearest first
    std::vector<Made> made;      // to be copied to their slots in this order, before drawing
    std::size_t needed = 0;      // tiles
    std::size_t missing = 0;     // of those, the ones still not there
    bool cache_too_small = false;  // more are needed than the cache holds
    // Of the wanted patches, those that are drawn coarser than wanted, the sum of the
    // levels they are coarser by, and the most.
    std::size_t wanted = 0;
    std::size_t coarser_patches = 0;
    std::size_t coarser_levels = 0;
    int coarsest_by = 0;
    int near_level = 0;  // of the drawn patch nearest to the eye by the LOD distance
};

class TileCache {
public:
    explicit TileCache(int tiles = detail_cache_tiles,
                       int tiles_per_frame = detail_tiles_per_frame);

    // Forgets every tile: the map has changed.
    void clear();
    std::size_t size() const { return slot_of_.size(); }

    // source is null where the cells alone are to be drawn, and else of the same map in
    // every call since clear().
    DetailFrame frame(const DetailSource* source, const DetailView& view);

private:
    struct Slot {
        PatchId patch;
        HeightRange levels;
        std::uint64_t last_used = 0;  // the frame; 0 without a tile
    };
    // What a view asks for (FRAME, 1).
    struct Wanted {
        std::vector<PatchId> patches;  // the wanted patches, the nearest first
        std::vector<PatchId> missing;  // needed tiles that are not there, as step 3 takes them
        std::vector<PatchId> needed;   // all needed tiles, in the order found
    };

    // Steps 1 and 2, for a view widened so many times. Marks the needed tiles that are
    // there as used in this frame.
    Wanted want(const DetailSource* source, const DetailView& view, double widening);
    // tile_level_bound, remembered: every frame needs it, and it reads many cells.
    HeightRange bound(const DetailSource& source, PatchId patch);
    // Step 2 where more tiles are needed than there are slots: those beyond, which want()
    // has marked, may be dropped again.
    void let_go_beyond_room(std::vector<PatchId> needed);
    // At most `most` slots for new tiles, the unused ones and then those unused longest
    // first, sparing the tiles used in this frame.
    std::vector<int> slots_for(std::size_t most) const;
    // Makes the first of these tiles, at most `most` and as many as there are slots for,
    // and returns how many.
    int make(const DetailSource& source, std::span<const PatchId> patches, int most,
             DetailFrame& frame);
    // Step 5: what is drawn, in view or not. missing_ is up to date.
    std::vector<ChosenPatch> drawn_over(const Wanted& wanted, const DetailView& view,
                                        int finest) const;
    // Adds those of them that are drawn, and the level nearest to the eye.
    void add_drawn(const std::vector<ChosenPatch>& chosen, const DetailView& view,
                   DetailFrame& frame) const;

    int tiles_per_frame_;
    std::vector<Slot> slots_;
    std::unordered_map<PatchId, int, PatchIdHash> slot_of_;
    std::unordered_map<PatchId, HeightRange, PatchIdHash> bounds_;
    std::unordered_set<PatchId, PatchIdHash> missing_;  // the view's needed tiles not there
    std::uint64_t frame_ = 0;
};

}  // namespace lm
