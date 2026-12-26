#include "sim/world.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "core/hash.hpp"
#include "core/version.hpp"
#include "sim/terrain.hpp"
#include "sim/uplift.hpp"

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

// Whether two fields have another grid or other bits.
bool differ(const Field2D<double>& a, const Field2D<double>& b) {
    return !same_grid(a, b) || hash_field(a) != hash_field(b);
}

}  // namespace

std::optional<std::string> world_difference(const World& a, const World& b) {
    if (!same_grid(a.bedrock, b.bedrock) || !same_grid(a.sediment, b.sediment)) {
        return "grid";
    }
    if (hash_field(a.bedrock) != hash_field(b.bedrock)) {
        return "bedrock";
    }
    if (hash_field(a.sediment) != hash_field(b.sediment)) {
        return "sediment";
    }
    if (differ(a.uplift_factor, b.uplift_factor)) {
        return "uplift";
    }
    if (differ(a.floor_width_m, b.floor_width_m) ||
        differ(a.river_cut_m_per_yr, b.river_cut_m_per_yr)) {
        return "floors";
    }
    const Geology& ga = a.geology;
    const Geology& gb = b.geology;
    if (differ(ga.offset_m, gb.offset_m) || ga.salt != gb.salt ||
        ga.layer_thickness_m != gb.layer_thickness_m || ga.hard_fraction != gb.hard_fraction ||
        ga.hard_k_factor != gb.hard_k_factor) {
        return "geology";
    }
    if (!(a.sea == b.sea)) {
        return "sea";
    }
    if (a.time_s != b.time_s) {
        return "time";
    }
    if (!(a.forcing == b.forcing)) {
        return "forcing";
    }
    if (a.seed != b.seed) {
        return "seed";
    }
    if (a.rng.state() != b.rng.state()) {
        return "rng";
    }
    return std::nullopt;
}

namespace {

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

// The value of a snapshot's scalar, which must be a whole number from 0 to 2^bits - 1.
std::uint32_t whole_scalar(const char* name, double value, int bits) {
    if (!(value >= 0.0 && value < std::ldexp(1.0, bits) && value == std::floor(value))) {
        throw std::invalid_argument(std::string("snapshot scalar '") + name + "' is not a " +
                                    std::to_string(bits) + "-bit integer");
    }
    return static_cast<std::uint32_t>(value);
}

// The seed of a snapshot, or nothing if it holds neither half.
std::optional<std::uint64_t> read_seed(const Snapshot& snapshot) {
    const double* low = snapshot.find_scalar(seed_low_name);
    const double* high = snapshot.find_scalar(seed_high_name);
    if (low == nullptr && high == nullptr) {
        return std::nullopt;
    }
    if (low == nullptr || high == nullptr) {
        throw std::invalid_argument(std::string("snapshot has no scalar '") +
                                    (low == nullptr ? seed_low_name : seed_high_name) +
                                    "', though it has the other half of the seed");
    }
    return std::uint64_t{whole_scalar(seed_high_name, *high, 31)} << 32 |
           whole_scalar(seed_low_name, *low, 32);
}

// The valley floors' two fields of a snapshot, into the world: both, or neither.
void read_floors(const Snapshot& snapshot, World& world) {
    if (snapshot.find(floor_width_name) == nullptr && snapshot.find(river_cut_name) == nullptr) {
        return;
    }
    world.floor_width_m = required_field(snapshot, floor_width_name);
    world.river_cut_m_per_yr = required_field(snapshot, river_cut_name);
    check_floor_fields(world);
}

// Sets each value whose scalar the snapshot has, and returns how many it has.
std::size_t read_scalars(const Snapshot& snapshot,
                         std::span<const std::pair<const char*, double*>> scalars) {
    std::size_t found = 0;
    for (const auto& [name, value] : scalars) {
        if (const double* saved = snapshot.find_scalar(name)) {
            *value = *saved;
            ++found;
        }
    }
    return found;
}

// The rock layers of a snapshot: all their names, or none.
Geology read_geology(const Snapshot& snapshot) {
    Geology geology;
    double salt = 0.0;
    const std::pair<const char*, double*> scalars[] = {
        {geology_salt_name, &salt},
        {geology_thickness_name, &geology.layer_thickness_m},
        {geology_hard_fraction_name, &geology.hard_fraction},
        {geology_hard_k_factor_name, &geology.hard_k_factor}};
    const std::size_t found = read_scalars(snapshot, scalars) +
                              (snapshot.find(geology_offset_name) != nullptr ? 1 : 0);
    if (found == 0) {
        return {};
    }
    if (found != std::size(scalars) + 1) {  // the offsets too
        throw std::invalid_argument("snapshot has only part of the rock layers (geology_*)");
    }
    geology.salt = whole_scalar(geology_salt_name, salt, 32);
    geology.offset_m = required_field(snapshot, geology_offset_name);
    return geology;
}

// The curve of the sea of a snapshot: all its scalars, or none.
SeaCurve read_sea(const Snapshot& snapshot) {
    SeaCurve sea;
    const std::pair<const char*, double*> scalars[] = {{sea_fall_name, &sea.fall_m},
                                                       {sea_fall_years_name, &sea.fall_yr},
                                                       {sea_rise_years_name, &sea.rise_yr},
                                                       {sea_high_years_name, &sea.high_yr}};
    const std::size_t found = read_scalars(snapshot, scalars);
    if (found == 0) {
        return {};
    }
    if (found != std::size(scalars)) {
        throw std::invalid_argument("snapshot has only part of the sea's curve (sea_*)");
    }
    if (!sea.moves()) {
        throw std::invalid_argument(std::string("snapshot scalar '") + sea_fall_name +
                                    "' must be above 0: a fixed sea is saved without its curve");
    }
    return sea;
}

// The curve of a sea that moves, which older programs would run as a fixed one.
void add_sea(Snapshot& snapshot, const SeaCurve& sea) {
    snapshot.scalars.insert(snapshot.scalars.end(), {{sea_fall_name, sea.fall_m},
                                                     {sea_fall_years_name, sea.fall_yr},
                                                     {sea_rise_years_name, sea.rise_yr},
                                                     {sea_high_years_name, sea.high_yr}});
    snapshot.least_version = 3;
}

}  // namespace

void check_floor_fields(const World& world) {
    const Field2D<double>& width = world.floor_width_m;
    const Field2D<double>& cut = world.river_cut_m_per_yr;
    if (width.empty() && cut.empty()) {
        return;
    }
    if (!same_grid(width, world.bedrock) || !same_grid(cut, world.bedrock)) {
        throw std::invalid_argument(
            "the widths and the cuts of the valley floors must both be on the world's grid");
    }
    for (std::size_t k = 0; k < width.size(); ++k) {
        if (!(std::isfinite(width.values()[k]) && width.values()[k] >= 0.0)) {
            throw std::invalid_argument(std::string("field '") + floor_width_name +
                                        "' has a value that is not finite and at least 0");
        }
        if (!std::isfinite(cut.values()[k])) {
            throw std::invalid_argument(std::string("field '") + river_cut_name +
                                        "' has a value that is not finite");
        }
    }
}

Xoshiro256ss make_world_rng(std::uint64_t seed) {
    constexpr std::uint64_t stream_tag = 0x73696d5f726e6721ULL;  // "sim_rng!"
    return Xoshiro256ss(splitmix64_mix(seed ^ stream_tag));
}

void check_forcing(const Forcing& forcing) {
    const auto check = [](const char* name, double rate) {
        if (!(std::isfinite(rate) && rate >= 0.0)) {
            throw std::invalid_argument(std::string("forcing: ") + name +
                                        " must be finite and at least 0, got " +
                                        std::to_string(rate));
        }
    };
    check(uplift_scalar_name, forcing.uplift_m_per_yr);
    check(rain_scalar_name, forcing.rain_m_per_yr);
}

void check_sea(const World& world) {
    check_sea_curve(world.sea);
    if (world.sea.moves() && !(world.time_s >= 0.0)) {
        throw std::invalid_argument("a world whose sea moves needs a time of at least 0");
    }
}

Forcing forcing_from_config(const Config& config) {
    return {config.uplift.rate_m_per_yr, config.climate.rain_m_per_yr};
}

Snapshot to_snapshot(const World& world, std::string config_text) {
    const Field2D<double>& grid = world.bedrock;
    if (!same_grid(grid, world.sediment)) {
        throw std::invalid_argument("to_snapshot: bedrock and sediment are on different grids");
    }
    check_forcing(world.forcing);
    check_sea(world);
    if (world.seed >> 63 != 0) {
        throw std::invalid_argument("to_snapshot: the seed must be below 2^63");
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
    snapshot.scalars = {{uplift_scalar_name, world.forcing.uplift_m_per_yr},
                        {rain_scalar_name, world.forcing.rain_m_per_yr},
                        {seed_low_name, static_cast<double>(world.seed & 0xffffffffULL)},
                        {seed_high_name, static_cast<double>(world.seed >> 32)}};
    snapshot.fields = {{"bedrock", world.bedrock}, {"sediment", world.sediment}};
    if (!world.uplift_factor.empty()) {
        if (!same_grid(grid, world.uplift_factor)) {
            throw std::invalid_argument("to_snapshot: the uplift map is on a different grid");
        }
        snapshot.fields.emplace_back(uplift_factor_name, world.uplift_factor);
    }
    if (!world.floor_width_m.empty() || !world.river_cut_m_per_yr.empty()) {
        check_floor_fields(world);
        snapshot.fields.emplace_back(floor_width_name, world.floor_width_m);
        snapshot.fields.emplace_back(river_cut_name, world.river_cut_m_per_yr);
    }
    const Geology& geology = world.geology;
    if (!geology.uniform()) {
        check_geology(geology, grid);
        snapshot.fields.emplace_back(geology_offset_name, geology.offset_m);
        snapshot.scalars.insert(
            snapshot.scalars.end(),
            {{geology_salt_name, static_cast<double>(geology.salt)},
             {geology_thickness_name, geology.layer_thickness_m},
             {geology_hard_fraction_name, geology.hard_fraction},
             {geology_hard_k_factor_name, geology.hard_k_factor}});
    }
    if (world.sea.moves()) {
        add_sea(snapshot, world.sea);
    }
    return snapshot;
}

LoadedWorld world_from_snapshot(const Snapshot& snapshot, const Forcing& fallback_forcing) {
    LoadedWorld loaded;
    World& world = loaded.world;
    const double* uplift = snapshot.find_scalar(uplift_scalar_name);
    const double* rain = snapshot.find_scalar(rain_scalar_name);
    if (uplift != nullptr && rain != nullptr) {
        world.forcing = {*uplift, *rain};
    } else if (uplift == nullptr && rain == nullptr) {
        world.forcing = fallback_forcing;
        loaded.forcing_from_fallback = true;
    } else {
        throw std::invalid_argument(
            std::string("snapshot has no scalar '") +
            (uplift == nullptr ? uplift_scalar_name : rain_scalar_name) +
            "', though it has the other part of the forcing");
    }
    check_forcing(world.forcing);
    world.bedrock = required_field(snapshot, "bedrock");
    world.sediment = required_field(snapshot, "sediment");
    if (snapshot.find(uplift_factor_name) != nullptr) {
        world.uplift_factor = required_field(snapshot, uplift_factor_name);
        for (const double factor : world.uplift_factor.values()) {
            if (!(factor >= -1.0 && factor <= 1.0)) {  // also refuses NaN
                throw std::invalid_argument(std::string("snapshot field '") + uplift_factor_name +
                                            "' has a value outside -1 to 1");
            }
        }
    }
    read_floors(snapshot, world);
    world.geology = read_geology(snapshot);
    check_geology(world.geology, world.bedrock);
    world.time_s = snapshot.time_s;
    world.sea = read_sea(snapshot);
    check_sea(world);
    const std::optional<std::uint64_t> seed = read_seed(snapshot);
    world.seed = seed.value_or(0);
    loaded.seed_from_fallback = !seed.has_value();
    world.rng = Xoshiro256ss::from_state(snapshot.rng_state);
    return loaded;
}

World world_on_ground(const Config& config, Field2D<double> bedrock) {
    World world;
    world.bedrock = std::move(bedrock);
    world.sediment = Field2D<double>(world.bedrock.nx(), world.bedrock.ny(), world.bedrock.dx(),
                                     world.bedrock.origin_x(), world.bedrock.origin_y());
    world.uplift_factor = make_uplift_factor(world.bedrock, config.boundary, config.uplift);
    world.geology = make_geology(world.bedrock, config.terrain.seed, config.geology);
    if (config.sea.moves()) {
        world.sea = config.sea;
    }
    world.forcing = forcing_from_config(config);
    world.seed = config.terrain.seed;
    world.rng = make_world_rng(world.seed);
    return world;
}

World generate_world(const Config& config) {
    return world_on_ground(config, generate_bedrock(config));
}

void refuse_moving_sea(const World& world) {
    if (world.sea.moves()) {
        throw std::runtime_error(
            "This world's sea level changes over time. The program cannot draw it yet. You can "
            "use lmcli run and info with this world.");
    }
}

}  // namespace lm
