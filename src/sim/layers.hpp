#pragma once

// Internal to lm_sim: TWO LAYERS (sim/evolution.hpp), which erosion, diffusion
// and landslides share.

#include <algorithm>

#include "core/ledger.hpp"

namespace lm::detail {

// TWO LAYERS for one cell whose ground moved from before to after. before_error
// bounds how far `before` is from the sum of the layers. Returns the bound on
// the rounding of the split, m.
inline double split_into_layers(double& bedrock, double& sediment, double before, double after,
                                double before_error) {
    const double d = after - before;
    if (-d <= sediment) {
        sediment = sediment + d;
        return half_spacing(sediment);
    }
    const bool had_sediment = sediment != 0.0;
    sediment = 0.0;
    bedrock = std::min(bedrock, after);
    return had_sediment ? 2.0 * before_error : 0.0;
}

// The same for a river cell that lost rock_cut > 0 m of rock under its gravel (THE GRAVEL
// COVER, sim/gravel.hpp): the sediment is what is left up to after.
inline double cut_into_layers(double& bedrock, double& sediment, double after, double rock_cut,
                              double before_error) {
    bedrock = std::min(bedrock - rock_cut, after);
    sediment = after - bedrock;
    return before_error + half_spacing(sediment);
}

}  // namespace lm::detail
