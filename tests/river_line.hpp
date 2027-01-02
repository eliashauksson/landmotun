#pragma once

// One river in a line, for the tests of what a step does to a river's bed.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "sim/erosion.hpp"
#include "sim/geology.hpp"
#include "sim/layers.hpp"
#include "test_worlds.hpp"

// A line of river cells, 3200 m long, that falls west to an outlet and starts flat, with
// 1200 m of further cells beside each that count into its N and area. Bare rock at first,
// which is raised, eroded and split into the two layers as a step does it
// (sim/evolution.hpp), with what the hillsides hand to each cell. Index 0 is the outlet, 1
// the river cell above it.
struct Line {
    static constexpr double base = 100.0;  // of the outlet, so that nothing is sea

    double dx;
    double n;
    double k = n == 1.0 ? 1e-4 : 3e-3;  // bedrock's
    double softer = 1.0;                // k_sediment / k
    double gravel_scale_m = 0.0;        // sim/gravel.hpp
    double dt_yr = 1000.0;
    std::size_t cells = static_cast<std::size_t>(3200.0 / dx);
    std::uint32_t beside = static_cast<std::uint32_t>(1200.0 / dx);
    lm::Field2D<double> bedrock = flat(base);
    lm::Field2D<double> sediment = flat(0.0);
    lm::Geology geology = {};  // uniform
    std::vector<double> height = {};  // of the ground over the outlet, m
    bool steady = false;
    int most_passes = 0;

    lm::Field2D<double> flat(double z) const {
        lm::Field2D<double> field(static_cast<int>(cells) + 1, 1, dx);
        field.fill(z);
        return field;
    }
    double drained(std::size_t i) const {
        return static_cast<double>((cells + 1 - std::max<std::size_t>(i, 1)) * (1 + beside));
    }
    // K A^m S^n of river cell i, with bedrock's K.
    double cut(std::size_t i) const {
        return k * std::sqrt(drained(i) * dx * dx) *
               std::pow((height[i] - height[i - 1]) / dx, n);
    }
    // Every river cell handed all the uplift of the cells beside it.
    std::vector<double> hillsides(double uplift) const {
        return std::vector<double>(cells + 1, uplift * beside);
    }
    // Steps under this uplift and with what is handed to each cell, both in m/yr.
    void step(int steps, double g, double uplift, const std::vector<double>& handed_m_per_yr,
              bool until_steady = false);
    // The same until it is steady.
    void run(double g, double uplift, const std::vector<double>& handed_m_per_yr) {
        step(20'000, g, uplift, handed_m_per_yr, true);
    }
};

inline void Line::step(int steps, double g, double uplift,
                       const std::vector<double>& handed_m_per_yr, bool until_steady) {
    // Of level ground: the way down the line is always the same.
    const lm::DepressionFill fill = lm::fill_depressions(flat(base), west_outlet);
    const lm::FlowRouting routing = lm::route_flow(flat(base), fill);
    lm::Field2D<std::uint32_t> upstream(bedrock.nx(), 1, dx);
    lm::Field2D<double> area = flat(0.0);
    std::vector<std::uint8_t> river(bedrock.size(), 1);
    river[0] = 0;
    std::vector<double> handed;
    for (std::size_t i = 0; i <= cells; ++i) {
        upstream.values()[i] = static_cast<std::uint32_t>(drained(i));
        area.values()[i] = drained(i) * dx * dx;
        handed.push_back(handed_m_per_yr[i] * dt_yr);
    }
    const bool covered = gravel_scale_m > 0.0;
    std::vector<double> rock_cut(covered ? bedrock.size() : 0, 0.0);
    lm::RawVector<double> q_in;
    lm::LakeGroups no_lakes;
    const double rise = uplift * dt_yr;
    const auto rock = bedrock.values();
    const auto cover = sediment.values();
    lm::Field2D<double> z = flat(0.0);
    for (std::size_t i = 0; i <= cells; ++i) {
        z.values()[i] = rock[i] + cover[i];
    }
    steady = false;
    for (int done = 0; done < steps && !steady; ++done) {
        const lm::Field2D<double> before = z;
        lm::Field2D<double> after_uplift = z;
        for (std::size_t i = 1; i <= cells; ++i) {
            after_uplift.values()[i] += rise;
        }
        const lm::ErosionReport report = lm::erode_and_deposit(
            z, after_uplift, sediment, fill, routing, area, upstream,
            {.k_dt = k * dt_yr, .m = 0.5, .n = n, .g = g, .rise_m = rise,
             .k_dt_sediment = softer * k * dt_yr, .g_sediment = g, .geology = &geology,
             .bedrock = bedrock.values(), .handed = handed,
             .gravel_scale_m = gravel_scale_m, .rock_cut = rock_cut},
            q_in, no_lakes, river);
        most_passes = std::max(most_passes, report.passes);
        for (std::size_t i = 1; i <= cells; ++i) {
            rock[i] += rise;
            if (!geology.uniform()) {
                geology.offset_m.values()[i] -= rise;
            }
            if (covered && rock_cut[i] > 0.0) {
                lm::detail::cut_into_layers(rock[i], cover[i], z.values()[i], rock_cut[i], 0.0);
            } else {
                lm::detail::split_into_layers(rock[i], cover[i], after_uplift.values()[i],
                                              z.values()[i], 0.0);
            }
        }
        steady = until_steady && largest_difference(z, before) < 1e-9;
    }
    height.clear();
    for (const double value : z.values()) {
        height.push_back(value - base);
    }
}
