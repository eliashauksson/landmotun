#pragma once

namespace lm {

// Height of the sea surface, metres. sim/depressions.hpp says which cells are
// sea for routing; the 3D view (core/view3d.hpp) draws all ground below this
// height as water.
inline constexpr double sea_level_m = 0.0;

}  // namespace lm
