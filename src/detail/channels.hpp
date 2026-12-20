#pragma once

// The river channels in the ground finer than a cell: the parts of the river lines near a box
// of cells, and what they do to the ground there. The rules are CHANNELS of detail/ground.hpp,
// whose names this uses.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "core/math.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"

namespace lm {

struct DetailSource;

inline constexpr double channel_least_area_m2 = 1e6;    // the least river with a channel: a choice
inline constexpr double channel_reach = 0.3;            // cells beyond the edge. No source
inline constexpr double channel_noise_reach = 0.15;     // the same, of the octaves. No source
inline constexpr double channel_bank_reach = 0.1;       // the same, of the banks. No source
inline constexpr double channel_bank_slope = 0.5;       // No source
inline constexpr double channel_water_fade = 0.5;       // of s'. No source
inline constexpr double channel_least_distance = 1e-9;  // cells: keeps the weights finite
// Moody & Troutman (2002), as docs/research/s46e-river-width.md quotes it; Leopold & Maddock
// (1953) give an exponent of 0.4.
inline constexpr double channel_depth_coefficient_m = 0.27;
inline constexpr double channel_depth_exponent = 0.39;
inline constexpr double channel_middle_depth = 1.5;   // of the mean depth: a parabola
inline constexpr double channel_most_depth_m = 10.0;  // the law's at about 10 000 m^3/s

// D: the mean depth of a river of this discharge (m^3/s, not negative).
double channel_depth_m(double discharge_m3_s);

// A straight part of a river line. Places are in cells; h and the rise go evenly from one end to
// the other.
struct ChannelPart {
    vec2 start;
    vec2 end;
    double start_bed_m;     // h
    double end_bed_m;
    double start_rise_m;    // rise
    double end_rise_m;
    double half_width;      // a, cells
    double depth_m;         // D
};

// The distance in cells from a point to the edge of a part's channel, below 0 inside it.
double beyond_edge(const ChannelPart& part, vec2 at);

// The cell that a point is nearest to, along one axis.
inline int nearest_cell(double at) { return static_cast<int>(std::floor(at + 0.5)); }

// The parts of every channel piece that can reach a point nearest to one of the cells from
// `first` to `last`, river_line_parts in a row for each piece, in the order of the pieces'
// cells. A piece's parts are all there if one of them may reach.
std::vector<ChannelPart> channel_parts(const DetailSource& source, CellIndex first,
                                       CellIndex last);

// What the parts near a point make of the free ground there (THE MOVE, THE CUT): moved from the
// first four, and C = min(max(moved, floor_m), cap_m).
struct ChannelPull {
    bool near = false;    // whether any part has e < channel_reach; without one moved is S
    double bed_m = 0.0;   // H
    double rise_m = 0.0;  // R
    double x = 1.0;       // least e / channel_reach
    double floor_m = -std::numeric_limits<double>::infinity();
    double cap_m = std::numeric_limits<double>::infinity();
};

// The channels near a box of cells, with the parts sorted by the cells they can reach.
class Channels {
public:
    Channels() = default;  // none
    Channels(const DetailSource& source, CellIndex first, CellIndex last);

    // At a point nearest to a cell of the box.
    ChannelPull at(double u, double v) const;

private:
    // One, with what `at` needs worked out.
    struct Part {
        vec2 start;
        vec2 along;
        double per_length_squared;
        double bed_m;
        double bed_change_m;
        double rise_m;
        double rise_change_m;
        double half_width;
        double middle_depth_m;
        double reach_squared;  // of half_width + channel_reach
    };

    double dx_m_ = 0.0;
    CellIndex first_;
    CellIndex last_;
    std::vector<Part> parts_;
    // The parts that can reach cell n of the box, row by row, are parts_[near_[k]] for k from
    // near_start_[n] up to, not including, near_start_[n + 1], in the order of parts_: so the
    // sums of a point are the same from every box. Both are empty without parts.
    std::vector<std::uint32_t> near_start_;
    std::vector<std::uint32_t> near_;
};

// What the channels can bring the ground to at the points nearest to some cells: from the lowest
// bottom to the highest h + rise (min_m > max_m without any). Without its octaves C is between
// these and G.
HeightRange channel_range(const DetailSource& source, CellIndex first, CellIndex last);

}  // namespace lm
