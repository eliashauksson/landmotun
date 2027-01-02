#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <memory>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/parallel.hpp"

namespace lm {

namespace detail {

// Leaves the values that a vector makes as they are in memory, so that the threads that
// fill a new field are the first to touch its pages: the system clears a page when it is
// first touched, which for a large field takes longer than filling it.
template <typename T>
struct RawAllocator : std::allocator<T> {
    using std::allocator<T>::allocator;
    void construct(T* place) noexcept { ::new (static_cast<void*>(place)) T; }
    void construct(T* place, const T& v) { ::new (static_cast<void*>(place)) T(v); }
};

}  // namespace detail

// For large arrays that aren't a Field2D: resize(n) leaves new values as they are in memory,
// so write them before reading them.
template <typename T>
using RawVector = std::vector<T, detail::RawAllocator<T>>;

// Gives the vector n values, all equal to value, on all threads.
template <typename T>
void fill_values(RawVector<T>& values, std::size_t n, const T& value) {
    values.clear();  // nothing to copy if it has to move
    values.resize(n);
    parallel_for(n, std::size_t{1} << 18, [&](std::size_t begin, std::size_t end) {
        std::fill(values.data() + begin, values.data() + end, value);
    });
}

// A 2D grid of square cells, stored row-major.
//
// Axes: i runs along x (east), j along y (north). i varies fastest in memory,
// so index(i, j) = j * nx + i.
//
// Geometry: cell (i, j) covers
//   x in [origin_x + i*dx, origin_x + (i+1)*dx)
//   y in [origin_y + j*dx, origin_y + (j+1)*dx)
// in world metres; (origin_x, origin_y) is the outer corner of cell (0, 0).
//
// Indices are int (signed) so neighbour offsets like i - 1 are natural;
// index() widens to std::size_t before multiplying.
template <typename T>
class Field2D {
    // std::vector<bool> packs bits: no real T&, no contiguous span. Use
    // std::uint8_t for masks instead.
    static_assert(!std::is_same_v<T, bool>, "Field2D<bool> is not supported; use std::uint8_t");

public:
    Field2D() = default;

    Field2D(int nx, int ny, double dx_m, double origin_x_m = 0.0, double origin_y_m = 0.0,
            const T& fill = T{})
        : nx_(nx), ny_(ny), dx_(dx_m), origin_x_(origin_x_m), origin_y_(origin_y_m) {
        if (nx <= 0 || ny <= 0) {
            throw std::invalid_argument("Field2D: nx and ny must be positive, got " +
                                        std::to_string(nx) + " x " + std::to_string(ny));
        }
        if (!(std::isfinite(dx_m) && dx_m > 0.0)) {
            throw std::invalid_argument("Field2D: dx must be finite and positive");
        }
        if (!(std::isfinite(origin_x_m) && std::isfinite(origin_y_m))) {
            throw std::invalid_argument("Field2D: origin must be finite");
        }
        data_.resize(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
        this->fill(fill);
    }

    Field2D(Field2D&&) = default;
    Field2D& operator=(Field2D&&) = default;
    Field2D(const Field2D& other)
        : nx_(other.nx_), ny_(other.ny_), dx_(other.dx_), origin_x_(other.origin_x_),
          origin_y_(other.origin_y_) {
        copy_from(other.data_);
    }
    Field2D& operator=(const Field2D& other) {
        if (this != &other) {
            copy_from(other.data_);  // first: if there is no room, nothing has changed
            nx_ = other.nx_;
            ny_ = other.ny_;
            dx_ = other.dx_;
            origin_x_ = other.origin_x_;
            origin_y_ = other.origin_y_;
        }
        return *this;
    }
    ~Field2D() = default;

    // --- Shape and geometry -------------------------------------------------

    int nx() const { return nx_; }
    int ny() const { return ny_; }
    double dx() const { return dx_; }  // cell size, metres
    double origin_x() const { return origin_x_; }
    double origin_y() const { return origin_y_; }
    double width_m() const { return static_cast<double>(nx_) * dx_; }
    double height_m() const { return static_cast<double>(ny_) * dx_; }

    std::size_t size() const { return data_.size(); }
    bool empty() const { return data_.empty(); }

    // World coordinates of cell centres, metres.
    double cell_x(int i) const { return origin_x_ + (static_cast<double>(i) + 0.5) * dx_; }
    double cell_y(int j) const { return origin_y_ + (static_cast<double>(j) + 0.5) * dx_; }

    // --- Indexing -----------------------------------------------------------

    bool in_bounds(int i, int j) const { return i >= 0 && i < nx_ && j >= 0 && j < ny_; }

    // Unchecked in release; asserts in debug.
    std::size_t index(int i, int j) const {
        assert(in_bounds(i, j));
        return static_cast<std::size_t>(j) * static_cast<std::size_t>(nx_) +
               static_cast<std::size_t>(i);
    }

    // Unchecked access (asserts in debug), for inner loops.
    T& operator()(int i, int j) { return data_[index(i, j)]; }
    const T& operator()(int i, int j) const { return data_[index(i, j)]; }

    // Checked access: throws std::out_of_range, like std::vector::at.
    T& at(int i, int j) {
        check(i, j);
        return data_[index(i, j)];
    }
    const T& at(int i, int j) const {
        check(i, j);
        return data_[index(i, j)];
    }

    // --- Bulk access --------------------------------------------------------

    // All values in memory order (row-major, i fastest).
    std::span<T> values() { return data_; }
    std::span<const T> values() const { return data_; }

    void fill(const T& v) {
        const T value = v;  // v may be one of these values
        in_blocks([&](std::size_t begin, std::size_t end) {
            std::fill(data_.data() + begin, data_.data() + end, value);
        });
    }

private:
    void check(int i, int j) const {
        if (!in_bounds(i, j)) {
            throw std::out_of_range("Field2D: (" + std::to_string(i) + ", " + std::to_string(j) +
                                    ") outside " + std::to_string(nx_) + " x " +
                                    std::to_string(ny_));
        }
    }

    int nx_ = 0;
    int ny_ = 0;
    double dx_ = 0.0;
    double origin_x_ = 0.0;
    double origin_y_ = 0.0;

    template <typename Body>
    void in_blocks(Body body) const {
        parallel_for(data_.size(), std::size_t{1} << 18, body);
    }

    using Values = RawVector<T>;

    void copy_from(const Values& values) {
        data_.resize(values.size());
        in_blocks([&](std::size_t begin, std::size_t end) {
            std::copy(values.data() + begin, values.data() + end, data_.data() + begin);
        });
    }

    Values data_;
};

// Whether two fields have the same cells at the same places.
template <typename A, typename B>
bool same_grid(const Field2D<A>& a, const Field2D<B>& b) {
    return a.nx() == b.nx() && a.ny() == b.ny() && a.dx() == b.dx() &&
           a.origin_x() == b.origin_x() && a.origin_y() == b.origin_y();
}

}  // namespace lm
