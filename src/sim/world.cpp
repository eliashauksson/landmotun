#include "sim/world.hpp"

#include <cassert>
#include <cstddef>

#include "sim/terrain.hpp"

namespace lm {

Field2D<double> World::elevation() const {
    assert(sediment.nx() == bedrock.nx() && sediment.ny() == bedrock.ny());
    Field2D<double> surface = bedrock;
    const auto out = surface.values();
    const auto loose = sediment.values();
    for (std::size_t k = 0; k < out.size(); ++k) {
        out[k] += loose[k];
    }
    return surface;
}

World generate_world(const Config& config) {
    World world;
    world.bedrock = generate_bedrock(config);
    world.sediment = Field2D<double>(world.bedrock.nx(), world.bedrock.ny(), world.bedrock.dx(),
                                     world.bedrock.origin_x(), world.bedrock.origin_y());
    return world;
}

}  // namespace lm
