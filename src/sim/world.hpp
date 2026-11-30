#pragma once

// The simulation state. For now only the two terrain layers.

#include "core/config.hpp"
#include "core/field2d.hpp"

namespace lm {

// Layered heightfield (D5). Both fields have the same grid.
struct World {
    Field2D<double> bedrock;   // top of the rock, metres
    Field2D<double> sediment;  // thickness of loose material on the rock, metres, >= 0

    // Ground surface, bedrock + sediment, metres. Returns a new field.
    Field2D<double> elevation() const;
};

// Initial state for a config: fBm bedrock (sim/terrain.hpp), no sediment.
World generate_world(const Config& config);

}  // namespace lm
