#include "sim/world.hpp"

#include <cassert>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "core/version.hpp"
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

namespace {

bool same_grid(const Field2D<double>& a, const Field2D<double>& b) {
    return a.nx() == b.nx() && a.ny() == b.ny() && a.dx() == b.dx() &&
           a.origin_x() == b.origin_x() && a.origin_y() == b.origin_y();
}

const Field2D<double>& required_field(const Snapshot& snapshot, const std::string& name) {
    const Field2D<double>* field = snapshot.find(name);
    if (field == nullptr) {
        throw std::invalid_argument("snapshot has no field '" + name + "'");
    }
    if (field->nx() != snapshot.nx || field->ny() != snapshot.ny || field->dx() != snapshot.dx_m ||
        field->origin_x() != snapshot.origin_x_m || field->origin_y() != snapshot.origin_y_m) {
        throw std::invalid_argument("snapshot field '" + name +
                                    "' is on a different grid from the snapshot");
    }
    return *field;
}

}  // namespace

Xoshiro256ss make_world_rng(std::uint64_t seed) {
    constexpr std::uint64_t stream_tag = 0x73696d5f726e6721ULL;  // "sim_rng!"
    return Xoshiro256ss(splitmix64_mix(seed ^ stream_tag));
}

Snapshot to_snapshot(const World& world, std::string config_text) {
    const Field2D<double>& grid = world.bedrock;
    if (!same_grid(grid, world.sediment)) {
        throw std::invalid_argument("to_snapshot: bedrock and sediment are on different grids");
    }
    Snapshot snapshot;
    snapshot.nx = grid.nx();
    snapshot.ny = grid.ny();
    snapshot.dx_m = grid.dx();
    snapshot.origin_x_m = grid.origin_x();
    snapshot.origin_y_m = grid.origin_y();
    snapshot.time_s = world.time_s;
    snapshot.rng_state = world.rng.state();
    snapshot.program_version = version_string();
    snapshot.config_text = std::move(config_text);
    snapshot.fields = {{"bedrock", world.bedrock}, {"sediment", world.sediment}};
    return snapshot;
}

World world_from_snapshot(const Snapshot& snapshot) {
    World world;
    world.bedrock = required_field(snapshot, "bedrock");
    world.sediment = required_field(snapshot, "sediment");
    world.time_s = snapshot.time_s;
    world.rng = Xoshiro256ss::from_state(snapshot.rng_state);
    return world;
}

World generate_world(const Config& config) {
    World world;
    world.bedrock = generate_bedrock(config);
    world.sediment = Field2D<double>(world.bedrock.nx(), world.bedrock.ny(), world.bedrock.dx(),
                                     world.bedrock.origin_x(), world.bedrock.origin_y());
    world.rng = make_world_rng(config.terrain.seed);
    return world;
}

}  // namespace lm
