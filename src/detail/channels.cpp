#include "detail/channels.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>

#include "core/parallel.hpp"
#include "core/river_shape.hpp"
#include "core/rng.hpp"
#include "detail/source.hpp"
#include "sim/noise.hpp"

namespace lm {
namespace {

// How far a piece can reach a point nearest to a cell from its own cell's: half a cell to the
// point, 1.5 cells of THE RIVER LINE, and the widest floor with its wall. Whole cells.
static_assert(river_max_half_width_cells <= floor_most_half_width);
constexpr int piece_search = static_cast<int>(0.5 + 1.5 + floor_most_half_width + channel_reach +
                                              floor_wall_most);

// A value at the three points of a piece's line.
struct AlongLine {
    double from;
    double bend;
    double to;

    // Level between equal values and exact at the ends, where pieces meet.
    double at(double t) const {
        return std::lerp(std::lerp(from, bend, t), std::lerp(bend, to, t), t);
    }
};

// A channel piece: its line, h, a, D, F and g.
struct Piece {
    RiverPiece line;
    AlongLine bed_m;
    double half_width;
    double depth_m;
    AlongLine half_floor;
    AlongLine gravel;
};

// F of a cell.
double cell_half_floor(const DetailSource& source, std::size_t k) {
    return source.floor_width_m == nullptr
               ? 0.0
               : std::min(source.floor_width_m->values()[k] / (2.0 * source.ground->dx()),
                          floor_most_half_width);
}

// g of a cell.
double cell_gravel_cover(const DetailSource& source, std::size_t k) {
    return source.floor_width_m == nullptr
               ? 0.0
               : std::min(source.sediment->values()[k] / gravel_full_m, 1.0);
}

// The level that the river of a cell runs at.
double river_bed_m(const DetailSource& source, std::size_t k) {
    const SourceCell cell = source_cell(source, k);
    return cell.water != 0.0 ? drawn_level(cell.ground_m, cell.water)
                             : cell.ground_m + source.lake_depth->values()[k];
}

bool is_wet(const DetailSource& source, std::size_t k) {
    return source_cell(source, k).water != 0.0;
}

std::uint8_t link_byte(const DetailSource& source, std::size_t k) {
    const std::size_t receiver = source.receiver->values()[k];
    const CellIndex from = cell_of(source, k);
    const CellIndex to = cell_of(source, receiver);
    return river_link_byte(to.i - from.i, to.j - from.j, source_cell(source, k).water,
                           source_cell(source, receiver).water);
}

// The channel piece of cell c, if it has one.
std::optional<Piece> channel_piece(const DetailSource& source, std::size_t c) {
    const double area_m2 = source.area_m2->values()[c];
    if (!(area_m2 >= channel_least_area_m2)) {
        return std::nullopt;
    }
    const std::size_t r = source.receiver->values()[c];
    const std::uint8_t link = link_byte(source, c);
    if ((link & river_source_bit) == 0 || is_wet(source, r)) {
        return std::nullopt;
    }
    const std::uint8_t receiver_link = link_byte(source, r);
    const std::size_t next = source.receiver->values()[r];
    const bool runs_on = (receiver_link & river_source_bit) != 0;
    const bool into_water = runs_on && is_wet(source, next);
    // The cell that the piece ends halfway to: r itself where it ends at r's centre.
    const std::size_t towards = runs_on && !into_water ? next : r;
    const auto along_line = [&](double (*of)(const DetailSource&, std::size_t)) {
        const double bend = of(source, r);
        return AlongLine{(of(source, c) + bend) / 2.0, bend, (bend + of(source, towards)) / 2.0};
    };
    AlongLine bed_m = along_line(river_bed_m);
    if (into_water) {
        bed_m.to = river_bed_m(source, next);  // the bed alone goes on down to the water
    }
    const double discharge = area_m2 * source.discharge_per_m2;
    return Piece{.line = river_piece(cell_of(source, c), link, receiver_link),
                 .bed_m = bed_m,
                 .half_width =
                     std::min(river_true_half_width_cells(discharge, source.ground->dx()),
                              river_max_half_width_cells),
                 .depth_m = channel_depth_m(discharge),
                 .half_floor = along_line(cell_half_floor),
                 .gravel = along_line(cell_gravel_cover)};
}

// n of a place, by which floors lie to one side of their rivers.
double wander_noise(std::uint64_t seed, vec2 at) {
    const std::uint64_t wander_seed = splitmix64_mix(seed ^ 0x77616e6465725f5fULL);  // "wander__"
    const auto octave = [&](std::uint64_t n, double per_cell) {
        return gradient_noise2((at.x + 0.31) * per_cell, (at.y + 0.17) * per_cell,
                               splitmix64_mix(wander_seed + n * SplitMix64::increment));
    };
    return 1.4 * octave(1, floor_wander_per_cell) + 0.42 * octave(2, 2.0 * floor_wander_per_cell);
}

// The floor's half-widths to the left and right of a place on a piece's line.
struct FloorSides {
    double left;
    double right;
};
FloorSides floor_sides(const Piece& piece, double t, vec2 at, std::uint64_t seed) {
    const double half = std::max(piece.half_floor.at(t), piece.half_width);
    // No shift: as below where the floor is no wider than the channel, which saves the noise, and
    // for a river without water, whose side of width 0 would end in a step past the line's end
    // (with little water it is a steep edge there).
    if (half == piece.half_width || piece.half_width == 0.0) {
        return {half, half};
    }
    const double shift = std::clamp(floor_wander * wander_noise(seed, at), -1.0, 1.0) *
                         (half - piece.half_width) * std::clamp(floor_wander_ends - half, 0.0, 1.0);
    // Rounding must not put an edge inside the channel.
    return {std::max(half + shift, piece.half_width), std::max(half - shift, piece.half_width)};
}

// How far from its line a piece can move the ground. A floor's one side is at most twice its
// half-width h, and where it wanders at most h + h (E - h) with E = floor_wander_ends, whose
// greatest value is ((E + 1) / 2)^2.
double piece_reach(const Piece& piece) {
    constexpr double most_wandering = (floor_wander_ends + 1.0) * (floor_wander_ends + 1.0) / 4.0;
    const double most = std::max({piece.half_width, piece.half_floor.from, piece.half_floor.bend,
                                  piece.half_floor.to});
    return std::max(most, std::min(2.0 * most, most_wandering)) + channel_reach + floor_wall_most;
}

// Where a part of a piece's line starts or ends, and what is there.
struct PartEnd {
    vec2 at;
    double bed_m;
    FloorSides floor;
    double gravel;
};

// The unit vector at right angles to a part, to its left.
vec2 left_of(vec2 start, vec2 end) {
    const vec2 along = end - start;
    const double length = std::sqrt(along.x * along.x + along.y * along.y);
    return {-along.y / length, along.x / length};
}

// The cells that the points of a box are nearest to.
struct CellBox {
    CellIndex first;
    CellIndex last;
};
CellBox nearest_cells(vec2 least, vec2 most) {
    return {{nearest_cell(least.x), nearest_cell(least.y)},
            {nearest_cell(most.x), nearest_cell(most.y)}};
}

// The box around some points, wider by this on each side.
CellBox box_around(std::initializer_list<vec2> points, double wider) {
    vec2 least = *points.begin();
    vec2 most = least;
    for (const vec2 point : points) {
        least = {std::min(least.x, point.x), std::min(least.y, point.y)};
        most = {std::max(most.x, point.x), std::max(most.y, point.y)};
    }
    return nearest_cells({least.x - wider, least.y - wider}, {most.x + wider, most.y + wider});
}

CellBox both(const CellBox& a, const CellBox& b) {
    return {{std::min(a.first.i, b.first.i), std::min(a.first.j, b.first.j)},
            {std::max(a.last.i, b.last.i), std::max(a.last.j, b.last.j)}};
}

}  // namespace

double beyond_edge(const ChannelPart& part, vec2 at) {
    const vec2 along = part.end - part.start;
    const double t = std::clamp(dot(at - part.start, along) / dot(along, along), 0.0, 1.0);
    return length(at - (part.start + t * along)) - part.half_width;
}

std::vector<ChannelPart> channel_parts(const DetailSource& source, CellIndex first,
                                       CellIndex last) {
    std::vector<ChannelPart> parts;
    if (source.receiver == nullptr) {
        return parts;
    }
    const Field2D<double>& ground = *source.ground;
    std::vector<Piece> pieces;
    CellBox around{first, last};  // the cells that G is asked in
    for (int j = std::max(first.j - piece_search, 0);
         j <= std::min(last.j + piece_search, ground.ny() - 1); ++j) {
        for (int i = std::max(first.i - piece_search, 0);
             i <= std::min(last.i + piece_search, ground.nx() - 1); ++i) {
            const std::optional<Piece> piece = channel_piece(source, ground.index(i, j));
            if (!piece) {
                continue;
            }
            const RiverPiece& line = piece->line;
            const CellBox reached =
                box_around({line.from, line.bend, line.to}, piece_reach(*piece));
            if (reached.first.i <= last.i && reached.last.i >= first.i &&
                reached.first.j <= last.j && reached.last.j >= first.j) {
                pieces.push_back(*piece);
                around = both(around, reached);
            }
        }
    }
    if (pieces.empty()) {
        return parts;
    }
    const SourceWindow window(source, around.first, around.last);
    parts.reserve(pieces.size() * river_line_parts);
    for (const Piece& piece : pieces) {
        const auto end_at = [&](int k) {
            const double t = static_cast<double>(k) / river_line_parts;
            const vec2 at = river_piece_point(piece.line, t);
            return PartEnd{.at = at,
                           .bed_m = piece.bed_m.at(t),
                           .floor = floor_sides(piece, t, at, source.seed),
                           .gravel = piece.gravel.at(t)};
        };
        PartEnd start = end_at(0);
        for (int k = 1; k <= river_line_parts; ++k) {
            const PartEnd end = end_at(k);
            const vec2 left = left_of(start.at, end.at);
            // The wall less the bed at an end of the part, where the valley's sides are above it.
            const auto rise_m = [&](const PartEnd& there) {
                const auto wall_end = [&](double half) {
                    return (half + floor_wall(half, piece.half_width)) * left;
                };
                const vec2 to_left = wall_end(there.floor.left);
                const vec2 to_right = wall_end(there.floor.right);
                const double wall_m = std::min(
                    window.smooth_ground(there.at.x + to_left.x, there.at.y + to_left.y),
                    window.smooth_ground(there.at.x - to_right.x, there.at.y - to_right.y));
                return std::max(wall_m - there.bed_m, 0.0);
            };
            parts.push_back({.start = start.at,
                             .end = end.at,
                             .start_bed_m = start.bed_m,
                             .end_bed_m = end.bed_m,
                             .start_rise_m = rise_m(start),
                             .end_rise_m = rise_m(end),
                             .half_width = piece.half_width,
                             .depth_m = piece.depth_m,
                             .start_left = start.floor.left,
                             .end_left = end.floor.left,
                             .start_right = start.floor.right,
                             .end_right = end.floor.right,
                             .start_gravel = start.gravel,
                             .end_gravel = end.gravel});
            start = end;
        }
    }
    return parts;
}

Channels::Channels(const DetailSource& source, CellIndex first, CellIndex last)
    : dx_m_(source.ground->dx()), first_(first), last_(last) {
    const std::vector<ChannelPart> found = channel_parts(source, first, last);
    if (found.empty()) {
        return;
    }
    parts_.reserve(found.size());
    const auto evenly = [](double from, double to) {
        return Evenly{.start = from, .change = to - from};
    };
    for (const ChannelPart& part : found) {
        const vec2 along = part.end - part.start;
        const double length_squared = along.x * along.x + along.y * along.y;
        const double reach = part.reach();
        parts_.push_back({.start = part.start,
                          .along = along,
                          .per_length_squared = 1.0 / length_squared,
                          .bed_m = evenly(part.start_bed_m, part.end_bed_m),
                          .rise_m = evenly(part.start_rise_m, part.end_rise_m),
                          .half_width = part.half_width,
                          .middle_depth_m = channel_middle_depth * part.depth_m,
                          .reach_squared = reach * reach,
                          .per_length = 1.0 / std::sqrt(length_squared),
                          .left = evenly(part.start_left, part.end_left),
                          .right = evenly(part.start_right, part.end_right),
                          .gravel = evenly(part.start_gravel, part.end_gravel)});
    }
    const int width = last.i - first.i + 1;
    // Calls visit(n, k) for every cell n of the box that part k can reach.
    const auto for_reached = [&](auto visit) {
        for (std::size_t k = 0; k < found.size(); ++k) {
            const CellBox box = box_around({found[k].start, found[k].end}, found[k].reach());
            for (int j = std::max(box.first.j, first.j); j <= std::min(box.last.j, last.j); ++j) {
                for (int i = std::max(box.first.i, first.i); i <= std::min(box.last.i, last.i);
                     ++i) {
                    visit(static_cast<std::size_t>((j - first.j) * width + i - first.i), k);
                }
            }
        }
    };
    near_ = NearLists(static_cast<std::size_t>(width * (last.j - first.j + 1)), for_reached);
}

ChannelPull Channels::at(double u, double v) const {
    ChannelPull pull;
    if (parts_.empty()) {
        return pull;
    }
    const CellIndex cell = nearest_cells({u, v}, {u, v}).first;
    const std::size_t n =
        static_cast<std::size_t>((std::clamp(cell.j, first_.j, last_.j) - first_.j) *
                                     (last_.i - first_.i + 1) +
                                 std::clamp(cell.i, first_.i, last_.i) - first_.i);
    double weights = 0.0;
    double beds = 0.0;
    double rises = 0.0;
    double gravels = 0.0;
    for (const std::uint32_t k : near_.of(n)) {
        const Part& part = parts_[k];
        const auto [t, off, distance_squared] = nearest_on(
            part.along, part.per_length_squared, u - part.start.x, v - part.start.y);
        if (distance_squared >= part.reach_squared) {
            continue;
        }
        const double distance = std::sqrt(distance_squared);
        const double sine =
            distance > 0.0 ? std::clamp((part.along.x * off.y - part.along.y * off.x) *
                                            part.per_length / distance,
                                        -1.0, 1.0)
                           : 0.0;
        const double left = part.left.at(t);
        const double right = part.right.at(t);
        const double half_floor =  // s_i
            std::min(std::lerp(right, left, (1.0 + sine) / 2.0),
                     (sine > 0.0 ? left : right) / std::max(std::abs(sine), 1e-9));
        const double wall = floor_wall(half_floor, part.half_width);
        // o_i < wall(s_i), as the test above has it, so that without a floor both say the same.
        if (const double reach = half_floor + wall; distance_squared >= reach * reach) {
            continue;
        }
        const double beyond_floor = std::max(distance - half_floor, 0.0);  // o_i
        const double beyond = std::max(distance - part.half_width, 0.0);   // e_i
        const double beside = half_floor - part.half_width;
        const double w = (beside + wall) / std::max(beyond, channel_least_distance) - 1.0;
        double bed_m = part.bed_m.at(t);
        weights += w * w;
        beds += w * w * bed_m;
        rises += w * w * part.rise_m.at(t);
        gravels += w * w * part.gravel.at(t);
        pull.x = std::min(pull.x, beyond_floor / wall);
        pull.beyond_floor = std::min(pull.beyond_floor, beyond_floor);
        pull.beyond = std::min(pull.beyond, beyond);
        pull.across = std::min(pull.across, beyond / std::max(beside, 1e-9));
        if (beyond < channel_bank_reach) {
            if (distance < part.half_width) {
                const double across = distance / part.half_width;
                bed_m -= part.middle_depth_m * (1.0 - across * across);
            }
            const double bank_m =
                channel_bank_slope * dx_m_ * beyond / (1.0 - beyond / channel_bank_reach);
            pull.floor_m = std::max(pull.floor_m, bed_m - bank_m);
            pull.cap_m = std::min(pull.cap_m, bed_m + bank_m);
        }
    }
    if (weights > 0.0) {
        pull.near = true;
        pull.bed_m = beds / weights;
        pull.rise_m = rises / weights;
        pull.gravel = gravels / weights;
    }
    return pull;
}

HeightRange channel_range(const DetailSource& source, CellIndex first, CellIndex last) {
    HeightRange range{.min_m = std::numeric_limits<double>::infinity(),
                      .max_m = -std::numeric_limits<double>::infinity()};
    for (const ChannelPart& part : channel_parts(source, first, last)) {
        range.min_m = std::min(range.min_m, std::min(part.start_bed_m, part.end_bed_m) -
                                                channel_middle_depth * part.depth_m);
        range.max_m = std::max({range.max_m, part.start_bed_m + part.start_rise_m,
                                part.end_bed_m + part.end_rise_m});
    }
    return range;
}

double cell_gravel(const DetailSource& source, std::size_t k) {
    // The width first: it is 0 on most cells, and whether a cell is wet takes longer to find.
    const double width_m =
        source.floor_width_m == nullptr ? 0.0 : source.floor_width_m->values()[k];
    if (width_m <= 0.0 || is_wet(source, k)) {
        return 0.0;
    }
    // What the fraying leaves of the gravel, over a floor without noise.
    constexpr double frayed = 1.0 - gravel_fade / 2.0;
    return gravel_most * frayed * cell_gravel_cover(source, k) *
           std::min(width_m / source.ground->dx(), 1.0);
}

Field2D<double> cell_gravels(const DetailSource& source) {
    if (source.floor_width_m == nullptr) {
        return {};
    }
    const Field2D<double>& ground = *source.ground;
    Field2D<double> gravels(ground.nx(), ground.ny(), ground.dx(), ground.origin_x(),
                            ground.origin_y());
    parallel_for(gravels.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            gravels.values()[k] = cell_gravel(source, k);
        }
    });
    return gravels;
}

}  // namespace lm
