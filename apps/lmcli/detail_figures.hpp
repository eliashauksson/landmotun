#pragma once

// What `lmcli detail` measures on the ground finer than a cell (detail/ground.hpp).

#include "core/view2d.hpp"
#include "detail/source.hpp"

namespace lmcli {

// Prints the figures of a level's ground (below 0) over the cells from `first` to `last`, both
// included: how far the ground of the dry cells is off their heights, the river channels, the
// cells beside water and how straight the shores are.
void print_detail_figures(const lm::DetailSource& source, int level, lm::CellIndex first,
                          lm::CellIndex last);

}  // namespace lmcli
