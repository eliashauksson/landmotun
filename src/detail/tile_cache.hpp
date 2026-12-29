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
//   5. gives what is then left to the needed tiles of the view ahead, if there is one: where
//      the eye will be a little later (core/flight.hpp, camera_ahead). The tiles of the view and
//      of the wider one are held by then, so it never takes the place of one of those. The
//      drawing knows nothing of it;
//   6. draws the wanted patches if no needed tile is missing. Else it draws choose_ready
//      (HELD BACK) with the same floor, where a square is ready unless it is needed and
//      missing. So a missing tile makes its own place coarser, and at most the squares
//      beside its parent (LOCAL).
// It makes at most tiles_per_frame tiles. Without a source there are no tiles, and the
// cells alone are drawn. A view is SETTLED when no needed tile is missing. It is then drawn
// without any COARSER bit: every vertex that one would force has slid fully by its distance
// already (NO CRACKS).
//
// FILLED. fill() is one FRAME that may make as many tiles as the cache has slots: every
// tile the view needs and those around it. A picture of a run is made with it, away from
// the GPU (session/sim_thread.hpp, DETAIL), and the renderer's cache then takes it all
// over (adopt). So the next frame of the same map and view finds every tile there.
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

// What a 3D picture of the orbit camera is drawn with, whatever the map.
struct DetailCamera {
    OrbitCamera camera;  // target.z is a drawn height, times exaggeration
    ViewportPx viewport;
    double exaggeration = 1.0;
};

// The camera raised as far as its eye needs to stay above the ground (eye_lift) as drawn on
// this level. The app raises its camera with it over the map on screen, and the
// simulation's worker over each picture it fills a cache for: the land moves under a still
// camera, and the two must agree on where the eye then is.
OrbitCamera lifted(OrbitCamera camera, const DetailSource& source, int level,
                   double exaggeration);

// The picture a frame is for.
struct DetailView {
    LodView lod;  // its floor is not read
    MapExtent map;
    HeightRange elevations;  // of the map's ground, true metres
    double sea_level_m = 0.0;  // of the map's sea, true metres
    double exaggeration = 1.0;
    mat4 view_projection;  // takes positions relative to anchor (core/view3d.hpp)
    CellIndex anchor_cell;
    vec3 anchor;  // its centre
};

// That picture of a map whose ground spans elevations (height_range) and whose sea stands at
// sea_m, the level of the source that the tiles are made from. The renderer draws
// with it and the simulation's worker makes tiles for it, so both ask for the same ones.
DetailView detail_view(const EyeView& eye, ViewportPx viewport, double exaggeration,
                       const MapExtent& map, HeightRange elevations, double sea_m);

// The numbers of a frame.
struct DetailStats {
    std::size_t needed = 0;   // tiles
    std::size_t missing = 0;  // of those, the ones still not there
    std::size_t made = 0;     // in this frame, also for around the view and the view ahead
    std::size_t ahead_needed = 0;  // by the view ahead; 0 without one or with nothing left for it
    // The wanted patches, how many of them are drawn coarser than wanted, the sum of the
    // levels they are coarser by, and the most.
    std::size_t wanted = 0;
    std::size_t coarser_patches = 0;
    std::size_t coarser_levels = 0;
    int coarsest_by = 0;
    int near_level = 0;  // of the drawn patch nearest to the eye by the LOD distance

    bool settled() const { return missing == 0; }
    // More tiles are needed than the cache holds, and it has made all it can for the view.
    bool full() const { return missing > 0 && made == 0; }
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
    DetailStats stats;
};

class TileCache {
public:
    explicit TileCache(int tiles = detail_cache_tiles,
                       int tiles_per_frame = detail_tiles_per_frame);

    // Forgets every tile: the map has changed.
    void clear();
    std::size_t size() const { return slot_of_.size(); }

    // source is null where the cells alone are to be drawn, and else of the same map in
    // every call since clear(). ahead is the view ahead (FRAME, 5), of the same map, or null.
    DetailFrame frame(const DetailSource* source, const DetailView& view,
                      const DetailView* ahead = nullptr);

    // FILLED: returns the tiles made, each to be copied to its slot.
    std::vector<DetailFrame::Made> fill(const DetailSource& source, const DetailView& view);

    // Becomes what filled is, in place of every tile held here, but keeps its own count of
    // tiles a frame. Throws std::invalid_argument if filled has another number of slots.
    void adopt(TileCache&& filled);

private:
    struct Slot {
        PatchId patch;
        HeightRange levels;
        std::uint64_t last_used = 0;  // the frame; 0 without a tile
    };
    struct Bound {
        HeightRange levels;
        bool with_channels = false;
    };
    // What a view asks for (FRAME, 1).
    struct Wanted {
        std::vector<ChosenPatch> patches;  // no COARSER bit is set
        std::vector<PatchId> needed;       // in the order of step 2
    };

    // FRAME, making at most `most` tiles.
    DetailFrame frame_making(std::size_t most, const DetailSource* source,
                             const DetailView& view, const DetailView* ahead);
    // Step 1, for a view widened so many times. The view's floor is FINEST, here and below.
    Wanted want(const DetailSource* source, const DetailView& view, double widening);
    // Step 2: marks those to hold as used in this frame, and returns those to make.
    std::vector<PatchId> hold(std::span<const PatchId> needed);
    // Whether a patch below level 0 may be in the picture, by tile_level_bound. That is
    // remembered: every frame needs it, and it reads many cells. The channels only widen it,
    // so they are left out until a patch is out of view without them.
    bool bound_in_view(const DetailSource& source, PatchId patch, const DetailView& view,
                       double widening);
    // At most `most` slots for new tiles, the unused ones and then those unused longest
    // first, sparing the tiles used in this frame.
    std::vector<int> slots_for(std::size_t most) const;
    // Makes the first of these tiles, as many as the slots and a frame of at most `most`
    // tiles allow.
    void make(const DetailSource& source, std::span<const PatchId> patches, std::size_t most,
              DetailFrame& frame);
    // Adds those of the patches that are drawn, and the level nearest to the eye.
    void add_drawn(std::span<const ChosenPatch> chosen, const DetailView& view,
                   DetailFrame& frame) const;

    int tiles_per_frame_;
    std::vector<Slot> slots_;
    std::unordered_map<PatchId, int, PatchIdHash> slot_of_;
    std::unordered_map<PatchId, Bound, PatchIdHash> bounds_;
    std::uint64_t frame_ = 0;
};

}  // namespace lm
