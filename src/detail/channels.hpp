#pragma once

// The river channels in the ground finer than a cell: the parts of the river lines near a box
// of cells, and what they do to the ground there. The rules are CHANNELS of detail/ground.hpp,
// whose names this uses.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/near_lists.hpp"

namespace lm {

struct DetailSource;

inline constexpr double channel_least_area_m2 = 1e6;    // the least river with a channel: a choice
inline constexpr double channel_reach = 0.3;            // cells beyond the edge. No source
inline constexpr double channel_noise_reach = 0.15;     // the same, of the octaves. No source
inline constexpr double channel_bank_reach = 0.1;       // the same, of the banks. No source
inline constexpr double channel_bank_slope = 0.5;       // No source
inline constexpr double channel_water_fade = 0.5;       // of s'. No source
inline constexpr double channel_least_distance = 1e-9;  // cells: keeps the weights finite
inline constexpr double channel_middle_depth = 1.5;     // of the mean depth: a parabola

// Valley floors. None has a source.
inline constexpr double floor_most_half_width = 5.0;    // cells: the search for pieces must end
inline constexpr double floor_wall_most = 0.7;          // cells that a wide floor adds to the wall
inline constexpr double floor_wander = 2.6;             // of the noise, held to -1..1
inline constexpr double floor_wander_ends = 2.0;        // cells of half-width
inline constexpr double floor_wander_per_cell = 0.08;   // lattice cells. A faster swing draws
                                                        // floors wider than they are stored
inline constexpr double floor_noise = 0.3;              // of the octaves, on the floor

// THE GRAVEL. None has a source but the first: the median sediment on the default world's river
// cells from 1 km^2.
inline constexpr double gravel_full_m = 0.3;
inline constexpr double gravel_edge = 0.06;             // cells beyond the floor
inline constexpr double gravel_most = 0.85;
inline constexpr double gravel_fade = 0.6;              // of the way across, up to the edge
inline constexpr double gravel_patches = 0.4;           // of the way across, that noise moves it
inline constexpr int gravel_octaves = 4;                // that move it, from level -2 on
inline constexpr double gravel_full_noise = 0.015;      // m of their sum per m of cell

// How far beyond its edge a floor of this half-width moves the ground, in cells: wall(s).
inline double floor_wall(double half_floor, double half_channel) {
    return channel_reach + std::min(half_floor - half_channel, floor_wall_most);
}

// A straight part of a river line. Places are in cells; what has a start and an end goes evenly
// from the one to the other.
struct ChannelPart {
    vec2 start;
    vec2 end;
    double start_bed_m;     // h
    double end_bed_m;
    double start_rise_m;    // rise
    double end_rise_m;
    double half_width;      // a, cells
    double depth_m;         // D
    double start_left;      // the floor's half-width to the left of the line, cells
    double end_left;
    double start_right;     // and to its right
    double end_right;
    double start_gravel;    // g
    double end_gravel;

    // How far from the line it can move the ground.
    double reach() const {
        const double widest = std::max({start_left, end_left, start_right, end_right});
        return widest + floor_wall(widest, half_width);
    }
};

// The distance in cells from a point to the edge of a part's channel, below 0 inside it.
double beyond_edge(const ChannelPart& part, vec2 at);

// The last whole number that is not above a value: the cell a square starts at.
inline int floor_int(double value) { return static_cast<int>(std::floor(value)); }

// The cell that a point is nearest to, along one axis.
inline int nearest_cell(double at) { return floor_int(at + 0.5); }

// The parts of every channel piece that can reach a point nearest to one of the cells from
// `first` to `last`, river_line_parts in a row for each piece, in the order of the pieces'
// cells. A piece's parts are all there if one of them may reach.
std::vector<ChannelPart> channel_parts(const DetailSource& source, CellIndex first,
                                       CellIndex last);

// What the parts near a point make of the free ground there (THE MOVE, THE CUT): moved from the
// first six, and C = min(max(moved, floor_m), cap_m). The last two are THE GRAVEL's.
struct ChannelPull {
    bool near = false;    // whether any part counts; without one moved is S
    double bed_m = 0.0;   // H
    double rise_m = 0.0;  // R
    double x = 1.0;
    double beyond_floor = std::numeric_limits<double>::infinity();  // o
    double beyond = std::numeric_limits<double>::infinity();        // e
    double floor_m = -std::numeric_limits<double>::infinity();
    double cap_m = std::numeric_limits<double>::infinity();
    double across = 1.0;
    double gravel = 0.0;  // share
};

// The channels near a box of cells, with the parts sorted by the cells they can reach.
class Channels {
public:
    Channels() = default;  // none
    Channels(const DetailSource& source, CellIndex first, CellIndex last);

    // At a point nearest to a cell of the box.
    ChannelPull at(double u, double v) const;

private:
    // What goes evenly from a part's start to its end.
    struct Evenly {
        double start;
        double change;
        double at(double t) const { return start + t * change; }
    };
    // One, with what `at` needs worked out.
    struct Part {
        vec2 start;
        vec2 along;
        double per_length_squared;
        Evenly bed_m;
        Evenly rise_m;
        double half_width;
        double middle_depth_m;
        double reach_squared;
        double per_length;
        Evenly left;
        Evenly right;
        Evenly gravel;
    };

    double dx_m_ = 0.0;
    CellIndex first_;
    CellIndex last_;
    std::vector<Part> parts_;
    NearLists near_;  // of the parts, by the cells of the box row by row. Empty without parts
};

// What the channels can bring the ground to at the points nearest to some cells: from the lowest
// bottom to the highest h + rise (min_m > max_m without any). Without its octaves C is between
// these and G.
HeightRange channel_range(const DetailSource& source, CellIndex first, CellIndex last);

// The gravel of cell k as level 0 shows it (THE GRAVEL), and of every cell, shared between
// threads: empty in a world without floors.
double cell_gravel(const DetailSource& source, std::size_t k);
Field2D<double> cell_gravels(const DetailSource& source);

}  // namespace lm
