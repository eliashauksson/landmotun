#include "core/river_lines.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "core/parallel.hpp"
#include "core/river_shape.hpp"
#include "core/view3d.hpp"

namespace lm {
namespace {

// The (di, dj) of each direction code, 0 to 8. shaders/terrain.frag has the same.
constexpr int river_offsets[9][2] = {{0, 0},  {0, 1},   {1, 1},  {1, 0}, {1, -1},
                                     {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}};

struct PiecePaint {
    double coverage;
    double size;
    RiverWidthRule rule;
};

// From a piece's nearest point to a pixel's centre, and the direction of the part it is on.
struct Nearest {
    vec2 away;
    vec2 along;
};

Nearest nearest_on(const RiverPiece& piece, vec2 at) {
    Nearest nearest;
    double least = std::numeric_limits<double>::infinity();
    vec2 start = piece.from;
    for (int part = 1; part <= river_line_parts; ++part) {
        const vec2 end = river_piece_point(piece, static_cast<double>(part) / river_line_parts);
        const vec2 along = end - start;
        const vec2 from_start = at - start;
        const double t = std::clamp(dot(from_start, along) / dot(along, along), 0.0, 1.0);
        const vec2 away = from_start - t * along;
        const double distance_squared = dot(away, away);
        if (distance_squared < least) {
            least = distance_squared;
            nearest = {away, along};
        }
        start = end;
    }
    return nearest;
}

// The paint of one piece on a pixel (PAINT). area_m2 is the area of the piece's cell.
PiecePaint piece_paint(const Rivers& rivers, double area_m2, const Nearest& nearest,
                       vec2 across, vec2 up) {
    const auto [away, along] = nearest;
    const double d = length(away);
    const double inverse_length = 1.0 / length(along);
    const vec2 u = d > 1e-6 ? vec2{away.x / d, away.y / d}
                            : vec2{-along.y * inverse_length, along.x * inverse_length};
    const double k = std::max(
        std::hypot(across.x * u.x + across.y * u.y, up.x * u.x + up.y * u.y), 1e-6);
    const double capped = std::min(k, river_max_cells_per_pixel);

    const double dx = rivers.area_m2.dx();
    const double q = area_m2 * rivers.discharge_per_m2;
    const double factor = std::clamp(std::sqrt(k * dx / river_true_width_pixel_m), 1.0,
                                     river_widest_factor(rivers.look));
    const double wanted = factor * river_true_half_width_cells(q, dx);
    const double by_law = std::min(wanted, river_max_half_width_cells);
    const double line = river_line_share(rivers.look) * capped * river_line_half_width_px(q);
    const RiverWidthRule rule = line >= by_law     ? RiverWidthRule::line
                                : by_law < wanted  ? RiverWidthRule::cap
                                : factor > 1.0     ? RiverWidthRule::widened
                                                   : RiverWidthRule::law;
    const double half_width = std::max(by_law, line);
    return {.coverage = std::clamp(
                std::min((half_width - d) / capped + 0.5, 2.0 * half_width / capped), 0.0, 1.0),
            .size = river_size(q),
            .rule = rule};
}

// Whether the box around a piece's three points is further than reach from a point, along
// either axis.
bool out_of_reach(const RiverPiece& piece, vec2 at, double reach) {
    const auto beyond = [reach](double p, double a, double b, double c) {
        return p < std::min({a, b, c}) - reach || p > std::max({a, b, c}) + reach;
    };
    return beyond(at.x, piece.from.x, piece.bend.x, piece.to.x) ||
           beyond(at.y, piece.from.y, piece.bend.y, piece.to.y);
}

}  // namespace

std::uint8_t river_link_byte(int di, int dj, double water, double receiver_water) {
    for (int code = 0; code < 9; ++code) {
        if (river_offsets[code][0] == di && river_offsets[code][1] == dj) {
            const bool source =
                code != 0 && water != water_sea && (water == 0.0 || receiver_water == 0.0);
            return static_cast<std::uint8_t>(code | (source ? river_source_bit : 0));
        }
    }
    throw std::invalid_argument("river_link_byte: the receiver is not a neighbour");
}

RiverPiece river_piece(CellIndex cell, std::uint8_t link, std::uint8_t receiver_link) {
    const int* step = river_offsets[link & river_direction_mask];
    const int* next = river_offsets[receiver_link & river_direction_mask];
    const double onward = (receiver_link & river_source_bit) != 0 ? 0.5 : 0.0;
    const vec2 bend{static_cast<double>(cell.i + step[0]), static_cast<double>(cell.j + step[1])};
    return {.from = {cell.i + 0.5 * step[0], cell.j + 0.5 * step[1]},
            .bend = bend,
            .to = {bend.x + onward * next[0], bend.y + onward * next[1]}};
}

vec2 river_piece_point(const RiverPiece& piece, double t) {
    const double s = 1.0 - t;
    return s * s * piece.from + 2.0 * t * s * piece.bend + t * t * piece.to;
}

double river_size(double discharge_m3_s) {
    return std::min(std::log(std::max(discharge_m3_s / river_small_discharge_m3_s, 1.0)) /
                        std::log(river_large_discharge_m3_s / river_small_discharge_m3_s),
                    1.0);
}

double river_true_half_width_cells(double discharge_m3_s, double dx_m) {
    return 0.5 * river_width_m(discharge_m3_s) / dx_m;
}

double river_line_half_width_px(double discharge_m3_s) {
    return std::lerp(river_small_line_px, river_large_line_px, river_size(discharge_m3_s));
}

RiverPaint river_paint(const Rivers& rivers, vec2 at, vec2 across, vec2 up) {
    const Field2D<std::uint8_t>& links = rivers.links;
    if (links.nx() != rivers.area_m2.nx() || links.ny() != rivers.area_m2.ny()) {
        throw std::invalid_argument("river_paint: the areas are on a different grid");
    }
    // A piece stays within 1.5 cells of its cell's centre along each axis, so only
    // cells within 1.5 + river_max_reach_cells of the pixel can cover it. The
    // shader searches less far where no river is that wide, with the same result.
    const double search = 1.5 + river_max_reach_cells;
    const auto first = [search](double p, int n) {
        return static_cast<int>(std::clamp(std::ceil(p - search), 0.0, static_cast<double>(n)));
    };
    const auto last = [search](double p, int n) {
        return static_cast<int>(
            std::clamp(std::floor(p + search), -1.0, static_cast<double>(n - 1)));
    };
    RiverPaint paint;
    double darkest = 0.0;  // the largest coverage * size
    for (int j = first(at.y, links.ny()); j <= last(at.y, links.ny()); ++j) {
        for (int i = first(at.x, links.nx()); i <= last(at.x, links.nx()); ++i) {
            const std::uint8_t link = links(i, j);
            const double area_m2 = rivers.area_m2(i, j);
            if ((link & river_source_bit) == 0 || !(area_m2 >= rivers.threshold_m2)) {
                continue;
            }
            const int* offset = river_offsets[link & river_direction_mask];
            const RiverPiece piece =
                river_piece({i, j}, link, links(i + offset[0], j + offset[1]));
            if (out_of_reach(piece, at, river_max_reach_cells)) {
                continue;
            }
            const PiecePaint p =
                piece_paint(rivers, area_m2, nearest_on(piece, at), across, up);
            if (p.coverage > paint.coverage) {
                paint.coverage = p.coverage;
                paint.rule = p.rule;
            }
            darkest = std::max(darkest, p.coverage * p.size);
        }
    }
    if (paint.coverage > 0.0) {
        paint.shade = darkest / paint.coverage;
    }
    return paint;
}

Field2D<float> nearby_river_areas(const Field2D<std::uint8_t>& links,
                                  const Field2D<double>& area_m2) {
    if (links.nx() != area_m2.nx() || links.ny() != area_m2.ny()) {
        throw std::invalid_argument("nearby_river_areas: the areas are on a different grid");
    }
    const auto blocks = [](int cells) {
        return (cells + river_block_cells - 1) / river_block_cells;
    };
    Field2D<float> own(blocks(links.nx()), blocks(links.ny()), links.dx() * river_block_cells);
    parallel_for(static_cast<std::size_t>(own.ny()), 16, [&](std::size_t begin, std::size_t end) {
        const int last = std::min(static_cast<int>(end) * river_block_cells, links.ny());
        for (int j = static_cast<int>(begin) * river_block_cells; j < last; ++j) {
            for (int i = 0; i < links.nx(); ++i) {
                if ((links(i, j) & river_source_bit) != 0) {
                    float& block = own(i / river_block_cells, j / river_block_cells);
                    block = std::max(block, static_cast<float>(area_m2(i, j)));
                }
            }
        }
    });
    Field2D<float> nearby(own.nx(), own.ny(), own.dx());
    parallel_for(static_cast<std::size_t>(own.ny()), 16, [&](std::size_t begin, std::size_t end) {
        for (int j = static_cast<int>(begin); j < static_cast<int>(end); ++j) {
            for (int i = 0; i < own.nx(); ++i) {
                float most = 0.0f;
                for (int v = std::max(j - 1, 0); v <= std::min(j + 1, own.ny() - 1); ++v) {
                    for (int u = std::max(i - 1, 0); u <= std::min(i + 1, own.nx() - 1); ++u) {
                        most = std::max(most, own(u, v));
                    }
                }
                nearby(i, j) = most;
            }
        }
    });
    return nearby;
}

}  // namespace lm
