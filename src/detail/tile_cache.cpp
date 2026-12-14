#include "detail/tile_cache.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>

namespace lm {
namespace {

// Far more than the looks of one frame go through (some 2000 to 4000 each), and 10 MB.
constexpr std::size_t most_bounds = 1u << 17;

HeightRange times(HeightRange levels, double exaggeration) {
    return {.min_m = levels.min_m * exaggeration, .max_m = levels.max_m * exaggeration};
}

// The drawn heights that hold every tile of a floor.
HeightRange of_any_tile(const DetailView& view, int floor_level) {
    return times(map_level_bound(view.elevations, view.map.dx, floor_level), view.exaggeration);
}

LodView with_floor(LodView lod, int floor_level) {
    lod.floor_level = floor_level;
    return lod;
}

}  // namespace

std::size_t TileCache::PatchHash::operator()(const PatchId& patch) const {
    std::uint64_t hash = 0;
    for (const int part : {patch.level, patch.x, patch.y}) {
        hash = (hash ^ static_cast<std::uint32_t>(part)) * 0x9e3779b97f4a7c15ULL;
        hash ^= hash >> 32;
    }
    return static_cast<std::size_t>(hash);
}

TileCache::TileCache(int tiles, int tiles_per_frame) : tiles_per_frame_(tiles_per_frame) {
    if (tiles < 1 || tiles_per_frame < 0) {
        throw std::invalid_argument("TileCache: it needs a tile, and a count of at least 0");
    }
    slots_.resize(static_cast<std::size_t>(tiles));
}

void TileCache::clear() {
    slot_of_.clear();
    bounds_.clear();
    std::ranges::fill(slots_, Slot{});
}

HeightRange TileCache::bound(const DetailSource& source, PatchId patch) {
    const auto [found, added] = bounds_.try_emplace(patch);
    if (added) {
        found->second = tile_level_bound(source, patch);
    }
    return found->second;
}

bool TileCache::lacks_a_tile(const DetailSource& source, const DetailView& view,
                             int floor_level) {
    const HeightRange of_tiles = of_any_tile(view, floor_level);
    const auto in_view = [&](PatchId patch, HeightRange drawn) {
        return patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor);
    };
    bool lacking = false;
    // A square of the floor's own level is not split, so it is a patch of the choice.
    choose_patches(with_floor(view.lod, floor_level), view.map, [&](PatchId square) {
        if (lacking || !in_view(square, of_tiles)) {
            return false;
        }
        lacking = square.level == floor_level && !slot_of_.contains(square) &&
                  in_view(square, times(bound(source, square), view.exaggeration));
        return !lacking;
    });
    return lacking;
}

TileCache::Floor TileCache::look(const DetailSource* source, const DetailView& view,
                                 int floor_level, double widening) {
    const HeightRange of_cells = shown_heights(view.elevations, view.exaggeration);
    const HeightRange of_tiles = of_any_tile(view, floor_level);
    const auto in_view = [&](PatchId patch, HeightRange drawn) {
        return patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor, widening);
    };
    Floor floor;
    // Most of the map is out of view at any height: no need to go into it.
    for (const PatchId patch :
         choose_patches(with_floor(view.lod, floor_level), view.map,
                        [&](PatchId square) { return in_view(square, of_tiles); })) {
        if (!in_view(patch, patch.level >= 0
                                ? of_cells
                                : times(bound(*source, patch), view.exaggeration))) {
            continue;
        }
        floor.patches.push_back(patch);
        if (patch.level < 0) {
            ++floor.tiles;
            if (!slot_of_.contains(patch)) {
                floor.missing.push_back(patch);
            }
        }
    }
    return floor;
}

std::size_t TileCache::hold(const Floor& floor) {
    std::size_t added = 0;
    for (const PatchId patch : floor.patches) {
        const auto cached = slot_of_.find(patch);
        if (cached == slot_of_.end()) {
            continue;
        }
        Slot& slot = slots_[static_cast<std::size_t>(cached->second)];
        slot.last_used = frame_;
        added += slot.held != holding_ ? 1 : 0;
        slot.held = holding_;
    }
    return added;
}

std::vector<int> TileCache::slots_for(std::size_t most, bool spare_used) const {
    std::vector<int> slots;
    for (std::size_t k = 0; k < slots_.size(); ++k) {
        if (slots_[k].held != holding_ && !(spare_used && slots_[k].last_used == frame_)) {
            slots.push_back(static_cast<int>(k));
        }
    }
    const std::size_t count = std::min(most, slots.size());
    std::ranges::partial_sort(slots, slots.begin() + static_cast<std::ptrdiff_t>(count), {},
                              [&](int slot) {
                                  return std::pair(
                                      slots_[static_cast<std::size_t>(slot)].last_used, slot);
                              });
    slots.resize(count);
    return slots;
}

int TileCache::make(const DetailSource& source, std::span<const PatchId> patches, int most,
                    bool spare_used, DetailFrame& frame) {
    const std::size_t wanted = std::min(patches.size(), static_cast<std::size_t>(most));
    if (wanted == 0) {
        return 0;
    }
    const std::vector<int> slots = slots_for(wanted, spare_used);
    // Made before a slot is given up: should that throw, the cache has not changed.
    std::vector<Tile> tiles = make_tiles(source, patches.first(slots.size()));
    for (std::size_t k = 0; k < slots.size(); ++k) {
        Slot& slot = slots_[static_cast<std::size_t>(slots[k])];
        slot_of_.erase(slot.patch);  // nothing for an unused slot, whose patch is of level 0
        slot = {.patch = tiles[k].patch,
                .levels = tiles[k].levels,
                .last_used = frame_,
                .held = holding_};
        slot_of_.emplace(slot.patch, slots[k]);
        frame.made.push_back({.slot = slots[k], .tile = std::move(tiles[k])});
    }
    return static_cast<int>(slots.size());
}

DetailFrame TileCache::frame(const DetailSource* source, const DetailView& view) {
    ++frame_;
    if (bounds_.size() > most_bounds) {
        bounds_.clear();
    }
    DetailFrame result;
    const int finest = source != nullptr ? detail_finest_level(view.map.dx) : 0;

    // 1. The finest floor that is complete.
    int drawn_level = finest;
    Floor drawn = look(source, view, drawn_level, 1.0);
    result.needed = drawn.tiles;
    std::optional<Floor> below;  // the floor below the drawn one, if it was looked at
    while (!drawn.missing.empty()) {
        below = std::move(drawn);
        ++drawn_level;
        while (drawn_level < 0 && lacks_a_tile(*source, view, drawn_level)) {
            ++drawn_level;
            below.reset();
        }
        drawn = look(source, view, drawn_level, 1.0);
    }

    // 2. The floors below it.
    int left = tiles_per_frame_;
    ++holding_;
    std::size_t held = hold(drawn);
    while (drawn_level > finest) {
        Floor next = below ? *std::exchange(below, std::nullopt)
                           : look(source, view, drawn_level - 1, 1.0);
        held += hold(next);
        if (held + next.missing.size() > slots_.size()) {
            result.cache_too_small = true;
            break;
        }
        const int made = make(*source, next.missing, left, false, result);
        left -= made;
        if (static_cast<std::size_t>(made) < next.missing.size()) {
            break;
        }
        drawn = std::move(next);
        --drawn_level;
        ++holding_;
        held = hold(drawn);
    }

    // 3. The tiles just outside the view.
    if (left > 0 && drawn_level < 0) {
        const Floor around = look(source, view, drawn_level, margin_widening);
        hold(around);
        make(*source, around.missing, left, true, result);
    }

    result.floor_level = drawn_level;
    result.patches.reserve(drawn.patches.size());
    for (const PatchId patch : drawn.patches) {
        if (patch.level >= 0) {
            result.patches.push_back({.patch = patch, .slot = -1});
            continue;
        }
        const int slot = slot_of_.at(patch);
        const HeightRange levels =
            times(slots_[static_cast<std::size_t>(slot)].levels, view.exaggeration);
        if (patch_in_view(patch, view.map, levels, view.view_projection, view.anchor)) {
            result.patches.push_back({.patch = patch, .slot = slot});
        }
    }
    return result;
}

}  // namespace lm
