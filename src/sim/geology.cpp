#include "sim/geology.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "sim/cell_loops.hpp"
#include "sim/noise.hpp"

namespace lm {

namespace {

void require(bool ok, const char* what) {
    if (!ok) {
        throw std::invalid_argument(what);
    }
}

// The numbers a world with layers needs, from a config or a snapshot.
void check_layers(double thickness_m, double hard_fraction, double hard_k_factor) {
    require(std::isfinite(thickness_m) && thickness_m > 0.0,
            "geology: the layer thickness must be finite and positive");
    require(hard_fraction >= 0.0 && hard_fraction <= 1.0,
            "geology: the hard fraction must be between 0 and 1");
    require(hard_k_factor > 0.0 && hard_k_factor <= 1.0,
            "geology: the hard rock's k factor must be above 0 and at most 1");
}

}  // namespace

Geology make_geology(const Field2D<double>& grid, std::uint64_t seed, const GeologyConfig& config) {
    Geology geology;
    if (config.hard_fraction == 0.0 || config.hard_k_factor == 1.0) {
        return geology;
    }
    check_layers(config.layer_thickness_m, config.hard_fraction, config.hard_k_factor);
    require(config.dip_deg >= 0.0 && config.dip_deg <= max_dip_deg,
            "geology: the dip must be between 0 and 89 degrees");
    require(config.dip_direction_deg >= 0.0 && config.dip_direction_deg <= 360.0,
            "geology: the dip direction must be between 0 and 360 degrees");
    require(std::isfinite(config.fold_amplitude_m) && config.fold_amplitude_m >= 0.0,
            "geology: the fold amplitude must be finite and at least 0");
    const bool folded = config.fold_amplitude_m != 0.0;
    // The noise takes coordinates below 2^52 wavelengths.
    const double farthest = std::max(std::abs(grid.cell_x(grid.nx() - 1)),
                                     std::abs(grid.cell_y(grid.ny() - 1)));
    require(!folded || farthest / config.fold_wavelength_m < 0x1p52,
            "geology: the fold wavelength is too small for the map");

    const double radians = std::numbers::pi / 180.0;
    const double bearing = config.dip_direction_deg * radians;
    const double east = std::sin(bearing);
    const double north = std::cos(bearing);
    const double slope = std::tan(config.dip_deg * radians);
    const std::uint64_t fold_seed = splitmix64_mix(seed ^ 0x67656f5f666f6c64ULL);  // "geo_fold"
    geology.salt = static_cast<std::uint32_t>(
        splitmix64_mix(seed ^ 0x67656f5f73616c74ULL) >> 32);  // "geo_salt"
    geology.layer_thickness_m = config.layer_thickness_m;
    geology.hard_fraction = config.hard_fraction;
    geology.hard_k_factor = config.hard_k_factor;
    geology.offset_m =
        Field2D<double>(grid.nx(), grid.ny(), grid.dx(), grid.origin_x(), grid.origin_y());
    parallel_for(static_cast<std::size_t>(grid.ny()), 4, [&](std::size_t begin, std::size_t end) {
        for (int j = static_cast<int>(begin); j < static_cast<int>(end); ++j) {
            const double y = grid.cell_y(j);
            for (int i = 0; i < grid.nx(); ++i) {
                const double x = grid.cell_x(i);
                const double fold =
                    folded ? config.fold_amplitude_m *
                                 gradient_noise2_m(x, y, config.fold_wavelength_m, fold_seed)
                           : 0.0;
                const double offset = slope * (x * east + y * north) + fold;
                require(std::isfinite(offset), "geology: an offset is not finite");
                geology.offset_m(i, j) = offset;
            }
        }
    });
    return geology;
}

void check_geology(const Geology& geology, const Field2D<double>& grid) {
    if (geology.uniform()) {
        return;
    }
    check_layers(geology.layer_thickness_m, geology.hard_fraction, geology.hard_k_factor);
    require(same_grid(geology.offset_m, grid), "geology: its offsets are on a different grid");
    const auto offsets = geology.offset_m.values();
    detail::each_cell(offsets.size(), [&](std::size_t k) {
        require(std::isfinite(offsets[k]), "geology: an offset is not finite");
    });
}

std::int64_t rock_layer(const Geology& geology, double zr) {
    constexpr double limit = 9e18;  // within std::int64_t
    const double bin = std::floor(zr / geology.layer_thickness_m);
    // Written so that a NaN becomes -limit.
    return static_cast<std::int64_t>(bin > -limit ? std::min(bin, limit) : -limit);
}

double layer_k_factor(const Geology& geology, std::int64_t layer) {
    const std::uint64_t h = splitmix64_mix(static_cast<std::uint64_t>(layer) ^ geology.salt);
    return u64_to_unit_double(h) < geology.hard_fraction ? geology.hard_k_factor : 1.0;
}

double rock_k_factor_at(const Field2D<double>& bedrock, const Geology& geology, std::size_t k) {
    const double zr = bedrock.values()[k] + geology.offset_m.values()[k];
    return layer_k_factor(geology, rock_layer(geology, zr));
}

Field2D<double> rock_k_factor(const Field2D<double>& bedrock, const Geology& geology) {
    check_geology(geology, bedrock);
    if (geology.uniform()) {
        return {};
    }
    Field2D<double> factor(bedrock.nx(), bedrock.ny(), bedrock.dx(), bedrock.origin_x(),
                           bedrock.origin_y());
    const auto out = factor.values();
    parallel_for(out.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            out[k] = rock_k_factor_at(bedrock, geology, k);
        }
    });
    return factor;
}

}  // namespace lm
