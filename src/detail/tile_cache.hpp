#pragma once

// Which tiles are kept, which are made in a frame, and how fine the ground is then drawn.
// No GL: the renderer (render/terrain_view.hpp) keeps the tiles' values on the GPU, each
// in the slot given here.
//
// FRAME. A floor (core/terrain_lod.hpp, CHOICE) has a SET: the patches below level 0 of
// its choice that may be in view by tile_level_bound, cached or not. It is COMPLETE when
// every tile of its set is cached. Only a complete floor is drawn, so patches always meet
// by the sliding rule, and detail arrives level by level. With FINEST =
// detail_finest_level(dx), each frame
//   1. draws the finest floor that is complete: FINEST, or the next one up that is, or
//      level 0, the cells alone, whose set is empty;
//   2. while that is above FINEST, makes the missing tiles of the floor below it, nearest
//      first. Once that floor is complete it is the one drawn, and the next is begun.
//      If the two sets do not fit the cache together, it stops here: a view that needs
//      more tiles than there are keeps the finest level that fits;
//   3. gives what is left of its count to the tiles just outside the view: the drawn
//      floor's choice in a view margin_widening times as wide and as high, nearest first,
//      so that a short turn of the camera finds them ready.
// It makes at most tiles_per_frame tiles. Without a source there are no tiles and the
// floor is 0.
//
// A tile goes to a free slot, or takes the place of the one unused longest. The sets of
// step 2 are held: neither loses a tile while the other is filled. So what earlier floors
// needed, and what is outside the view, never keeps a finer level out. Step 3 takes the
// place only of tiles that this frame has no use for.
//
// Of the drawn floor's set, the tiles whose own range of levels is out of view are not
// drawn. They stay in the set: were they left out of it, one could be dropped, and the
// floor would not be complete without it, since only its bound is known then.

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "core/math.hpp"
#include "core/terrain_lod.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"

namespace lm {

inline constexpr int detail_cache_tiles = 4096;
// The user's choice, for turns that keep their detail, at some 10 ms a frame while tiles are
// missing (docs/plans/s46a-plan.md, Execute notes).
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
        int slot = -1;  // of its tile; -1 from level 0 up
    };
    struct Made {
        int slot = 0;
        Tile tile;
    };
    int floor_level = 0;
    std::vector<Drawn> patches;  // in view, the nearest first
    std::vector<Made> made;      // to be copied to their slots in this order, before drawing
    std::size_t needed = 0;      // tiles in the finest floor's set
    bool cache_too_small = false;  // step 2 stopped as the next floor does not fit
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
        std::uint64_t held = 0;       // the holding it was last part of
    };
    struct PatchHash {
        std::size_t operator()(const PatchId& patch) const;
    };
    // A floor's choice, but what is certainly out of view.
    struct Floor {
        std::vector<PatchId> patches;
        std::vector<PatchId> missing;  // those whose tile is not cached
        std::size_t tiles = 0;         // how many are below level 0
    };

    Floor look(const DetailSource* source, const DetailView& view, int floor_level,
               double widening);
    // Whether a tile of the floor's own level is missing from its set. False does not say
    // that the floor is complete, but true comes quickly, and most floors that are not
    // complete lack the tiles nearest to the eye.
    bool lacks_a_tile(const DetailSource& source, const DetailView& view, int floor_level);
    // tile_level_bound, remembered: every look needs it, and it reads many cells.
    HeightRange bound(const DetailSource& source, PatchId patch);
    // Marks the cached tiles of a floor as used in this frame and as held. Returns how
    // many were not held already.
    std::size_t hold(const Floor& floor);
    // At most `most` slots for new tiles, the unused ones and then those unused longest
    // first. spare_used: the tiles this frame has used are spared too, not only those held.
    std::vector<int> slots_for(std::size_t most, bool spare_used) const;
    // Makes the first of these tiles, at most `most` and as many as there are slots for,
    // and returns how many.
    int make(const DetailSource& source, std::span<const PatchId> patches, int most,
             bool spare_used, DetailFrame& frame);

    int tiles_per_frame_;
    std::vector<Slot> slots_;
    std::unordered_map<PatchId, int, PatchHash> slot_of_;
    std::unordered_map<PatchId, HeightRange, PatchHash> bounds_;
    std::uint64_t frame_ = 0;
    std::uint64_t holding_ = 0;
};

}  // namespace lm
