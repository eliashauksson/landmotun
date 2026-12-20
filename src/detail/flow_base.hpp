#pragma once

// Where the water runs between the cells of a box, for the base surface of the ground finer than
// a cell: which way each square of centres is cut, and how far the ground is rounded at a point.
// The rules are THE FLOW FACETS and THE ROUNDING of detail/ground.hpp, whose names this uses.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"

namespace lm {

struct DetailSource;

class FlowLinks {
public:
    FlowLinks() = default;  // none
    // Of the cells of a box, whose south-west one is `first`. water holds their drawn water
    // values. A link whose receiver is outside the box is left out, so what is asked for must
    // need no such link. Without receivers in the source there are none.
    FlowLinks(const DetailSource& source, const Field2D<double>& water, CellIndex first);

    // alpha of the square whose south-west corner is the centre of cell (i, j), where T is
    // `twist`. The square may be outside the box or the map: it has no links then.
    double share(int i, int j, double twist) const {
        const int column = i - first_.i;
        const int row = j - first_.j;
        Diagonals links;
        if (!diagonals_.empty() && column >= 0 && column < width_ && row >= 0 && row < height_) {
            links = diagonals_[static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) +
                               static_cast<std::size_t>(column)];
        }
        return twist >= 0.0 ? 1.0 - links.back : links.slash;
    }
    // h at a point.
    double rounding(double u, double v) const;

private:
    // The largest say of the links along each diagonal of a square.
    struct Diagonals {
        double slash = 0.0;
        double back = 0.0;
    };
    // A link with a stream above 0 at either end: s(t) = stream + t stream_change.
    struct Stream {
        vec2 start;
        vec2 along;
        double per_length_squared;
        double stream;
        double stream_change;
    };

    CellIndex first_;
    int width_ = 0;
    int height_ = 0;
    std::vector<Diagonals> diagonals_;  // of the square north-east of each cell, row by row
    std::vector<Stream> streams_;
    // The streams that can round a point nearest to cell n of the box are streams_[near_[k]] for
    // k from near_start_[n] up to, not including, near_start_[n + 1]. Both are empty without
    // streams.
    std::vector<std::uint32_t> near_start_;
    std::vector<std::uint32_t> near_;
};

}  // namespace lm
