#pragma once

// The mean of a surface over a cell, for the tests of lm_detail.

#include <array>
#include <cstddef>

// The mean of value(u, v) over cell (i, j), by 4-point Gauss-Legendre along each axis
// of `pieces` x `pieces` parts: exact for polynomials up to degree 7 along an axis,
// which the surface is on each lattice cell of its finest octave (degree 6).
template <typename Value>
inline double mean_over_cell(int i, int j, int pieces, Value value) {
    constexpr std::array<double, 4> nodes = {-0.86113631159405258, -0.33998104358485626,
                                             0.33998104358485626, 0.86113631159405258};
    constexpr std::array<double, 4> weights = {0.34785484513745386, 0.65214515486254614,
                                               0.65214515486254614, 0.34785484513745386};
    const double half = 0.5 / pieces;
    double sum = 0.0;
    for (int b = 0; b < pieces; ++b) {
        for (int a = 0; a < pieces; ++a) {
            for (std::size_t q = 0; q < 4; ++q) {
                for (std::size_t p = 0; p < 4; ++p) {
                    const double u = i - 0.5 + (2 * a + 1 + nodes[p]) * half;
                    const double v = j - 0.5 + (2 * b + 1 + nodes[q]) * half;
                    sum += weights[p] * weights[q] * value(u, v);
                }
            }
        }
    }
    return sum / (4.0 * pieces * pieces);
}

// The lattice cells along a cell of the finest octave of a level; 1 without octaves.
inline int pieces_of(int level) { return 1 << (-level - 1); }
