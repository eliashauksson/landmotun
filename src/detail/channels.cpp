#include "detail/channels.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>

#include "detail/ground.hpp"

namespace lm {
namespace {

// How far a piece can reach a point nearest to a cell from its own cell's: half a cell to the
// point, 1.5 cells of THE RIVER LINE, and the widest channel with its reach. Whole cells.
constexpr int piece_search =
    static_cast<int>(0.5 + 1.5 + river_max_half_width_cells + channel_reach);

// A channel piece: its line, h at the line's three points, a and D.
struct Piece {
    RiverPiece line;
    double from_m;
    double bend_m;
    double to_m;
    double half_width;
    double depth_m;
};

CellIndex cell_of(const DetailSource& source, std::size_t k) {
    const std::size_t nx = static_cast<std::size_t>(source.ground->nx());
    return {static_cast<int>(k % nx), static_cast<int>(k / nx)};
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
    const double bend_m = river_bed_m(source, r);
    double to_m = bend_m;
    if ((receiver_link & river_source_bit) != 0) {
        const std::size_t next = source.receiver->values()[r];
        const double next_m = river_bed_m(source, next);
        to_m = is_wet(source, next) ? next_m : (bend_m + next_m) / 2.0;
    }
    const double discharge = area_m2 * source.discharge_per_m2;
    return Piece{.line = river_piece(cell_of(source, c), link, receiver_link),
                 .from_m = (river_bed_m(source, c) + bend_m) / 2.0,
                 .bend_m = bend_m,
                 .to_m = to_m,
                 .half_width =
                     std::min(river_true_half_width_cells(discharge, source.ground->dx()),
                              river_max_half_width_cells),
                 .depth_m = channel_depth_m(discharge)};
}

// The cells that the points of a box are nearest to.
struct CellBox {
    CellIndex first;
    CellIndex last;
};
CellBox nearest_cells(vec2 least, vec2 most) {
    const auto nearest = [](double at) { return static_cast<int>(std::floor(at + 0.5)); };
    return {{nearest(least.x), nearest(least.y)}, {nearest(most.x), nearest(most.y)}};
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

// h(t) of a piece: level between level heights and exact at its ends, where pieces meet.
double bed_at(const Piece& piece, double t) {
    return std::lerp(std::lerp(piece.from_m, piece.bend_m, t),
                     std::lerp(piece.bend_m, piece.to_m, t), t);
}

}  // namespace

double channel_depth_m(double discharge_m3_s) {
    return std::min(channel_depth_coefficient_m * std::pow(discharge_m3_s, channel_depth_exponent),
                    channel_most_depth_m);
}

std::vector<ChannelPart> channel_parts(const DetailSource& source, CellIndex first,
                                       CellIndex last) {
    std::vector<ChannelPart> parts;
    if (source.receiver == nullptr) {
        return parts;
    }
    const Field2D<double>& ground = *source.ground;
    std::vector<Piece> pieces;
    CellBox around{first, last};  // the cells nearest to the pieces' points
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
                box_around({line.from, line.bend, line.to}, piece->half_width + channel_reach);
            if (reached.first.i <= last.i && reached.last.i >= first.i &&
                reached.first.j <= last.j && reached.last.j >= first.j) {
                pieces.push_back(*piece);
                around = both(around, box_around({line.from, line.bend, line.to}, 0.0));
            }
        }
    }
    if (pieces.empty()) {
        return parts;
    }
    const SourceWindow window(source, {around.first.i - 2, around.first.j - 2},
                              {around.last.i + 2, around.last.j + 2});
    parts.reserve(pieces.size() * river_line_parts);
    for (const Piece& piece : pieces) {
        vec2 start = piece.line.from;
        double start_bed_m = piece.from_m;
        double start_offset_m = start_bed_m - window.smooth_ground(start.x, start.y);
        for (int k = 1; k <= river_line_parts; ++k) {
            const double t = static_cast<double>(k) / river_line_parts;
            const vec2 end = river_piece_point(piece.line, t);
            const double end_bed_m = bed_at(piece, t);
            const double end_offset_m = end_bed_m - window.smooth_ground(end.x, end.y);
            parts.push_back({.start = start,
                             .end = end,
                             .start_bed_m = start_bed_m,
                             .end_bed_m = end_bed_m,
                             .start_offset_m = start_offset_m,
                             .end_offset_m = end_offset_m,
                             .half_width = piece.half_width,
                             .depth_m = piece.depth_m});
            start = end;
            start_bed_m = end_bed_m;
            start_offset_m = end_offset_m;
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
    for (const ChannelPart& part : found) {
        const vec2 along = part.end - part.start;
        const double reach = part.half_width + channel_reach;
        parts_.push_back({.start = part.start,
                          .along = along,
                          .per_length_squared = 1.0 / (along.x * along.x + along.y * along.y),
                          .bed_m = part.start_bed_m,
                          .bed_change_m = part.end_bed_m - part.start_bed_m,
                          .offset_m = part.start_offset_m,
                          .offset_change_m = part.end_offset_m - part.start_offset_m,
                          .half_width = part.half_width,
                          .middle_depth_m = channel_middle_depth * part.depth_m,
                          .reach_squared = reach * reach});
    }
    const int width = last.i - first.i + 1;
    // Calls visit(n, k) for every cell n of the box that part k can reach.
    const auto for_reached = [&](auto visit) {
        for (std::size_t k = 0; k < found.size(); ++k) {
            const CellBox box = box_around({found[k].start, found[k].end},
                                           found[k].half_width + channel_reach);
            for (int j = std::max(box.first.j, first.j); j <= std::min(box.last.j, last.j); ++j) {
                for (int i = std::max(box.first.i, first.i); i <= std::min(box.last.i, last.i);
                     ++i) {
                    visit(static_cast<std::size_t>((j - first.j) * width + i - first.i), k);
                }
            }
        }
    };
    near_start_.assign(static_cast<std::size_t>(width * (last.j - first.j + 1)) + 1, 0);
    for_reached([&](std::size_t n, std::size_t) { ++near_start_[n + 1]; });
    for (std::size_t n = 1; n < near_start_.size(); ++n) {
        near_start_[n] += near_start_[n - 1];
    }
    near_.resize(near_start_.back());
    std::vector<std::uint32_t> next(near_start_.begin(), near_start_.end() - 1);
    for_reached([&](std::size_t n, std::size_t k) {
        near_[next[n]++] = static_cast<std::uint32_t>(k);
    });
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
    double offsets = 0.0;
    double nearest = channel_reach;  // the least e
    for (std::uint32_t k = near_start_[n]; k < near_start_[n + 1]; ++k) {
        const Part& part = parts_[near_[k]];
        const vec2 from_start{u - part.start.x, v - part.start.y};
        const double t = std::clamp(
            (from_start.x * part.along.x + from_start.y * part.along.y) * part.per_length_squared,
            0.0, 1.0);
        const double away_x = from_start.x - t * part.along.x;
        const double away_y = from_start.y - t * part.along.y;
        const double distance_squared = away_x * away_x + away_y * away_y;
        if (distance_squared >= part.reach_squared) {
            continue;
        }
        const double distance = std::sqrt(distance_squared);
        const double beyond = std::max(distance - part.half_width, 0.0);  // e
        const double w = channel_reach / std::max(beyond, channel_least_distance) - 1.0;
        weights += w * w;
        offsets += w * w * (part.offset_m + t * part.offset_change_m);
        nearest = std::min(nearest, beyond);
        if (beyond < channel_bank_reach) {
            double bed_m = part.bed_m + t * part.bed_change_m;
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
        const double x = nearest / channel_reach;
        const double fade = 1.0 - x * x;
        pull.offset_m = offsets / weights * fade * fade;
    }
    return pull;
}

ChannelRange channel_range(const DetailSource& source, CellIndex first, CellIndex last) {
    ChannelRange range;
    for (const ChannelPart& part : channel_parts(source, first, last)) {
        range.least_offset_m =
            std::min({range.least_offset_m, part.start_offset_m, part.end_offset_m});
        range.most_offset_m =
            std::max({range.most_offset_m, part.start_offset_m, part.end_offset_m});
        const auto [low_m, high_m] = std::minmax(part.start_bed_m, part.end_bed_m);
        range.beds.min_m =
            std::min(range.beds.min_m, low_m - channel_middle_depth * part.depth_m);
        range.beds.max_m = std::max(range.beds.max_m, high_m);
    }
    return range;
}

}  // namespace lm
