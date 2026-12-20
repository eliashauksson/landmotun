#pragma once

// Where the water runs between the cells of a box, for the base surface of the ground finer than
// a cell: which way each square of centres is cut, and how far the ground is rounded at a point.
// The rules are THE FLOW FACETS and THE ROUNDING of detail/ground.hpp, whose names this uses.

#include <cstddef>
#include <vector>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"
#include "detail/near_lists.hpp"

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
        if (diagonals_.in_bounds(column, row)) {
            links = diagonals_(column, row);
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
    Field2D<Diagonals> diagonals_;  // of the square north-east of each cell
    std::vector<Stream> streams_;
    NearLists near_;  // of the streams, by the cells of diagonals_. Empty without streams
};

}  // namespace lm
