#include "sim/uplift.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace lm {

namespace {

constexpr double far = 1e18;  // "no source yet": larger than any squared distance

// Lower envelope of the parabolas y = f[q] + (x - q)^2, evaluated at x = 0..n-1
// (Felzenszwalb & Huttenlocher 2012). Exact for integers below 2^53.
void transform_line(const double* f, double* out, int n, int* v, double* z) {
    int k = 0;
    v[0] = 0;
    z[0] = -std::numeric_limits<double>::infinity();
    z[1] = std::numeric_limits<double>::infinity();
    for (int q = 1; q < n; ++q) {
        double s = 0.0;
        for (;;) {
            const int p = v[k];
            s = ((f[q] + static_cast<double>(q) * q) - (f[p] + static_cast<double>(p) * p)) /
                (2.0 * (q - p));
            if (s <= z[k] && k > 0) {
                --k;
            } else {
                break;
            }
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = std::numeric_limits<double>::infinity();
    }
    k = 0;
    for (int x = 0; x < n; ++x) {
        while (z[k + 1] < x) {
            ++k;
        }
        const double dx = x - v[k];
        out[x] = dx * dx + f[v[k]];
    }
}

}  // namespace

Field2D<std::int64_t> squared_distance_to(const Field2D<std::uint8_t>& source) {
    const int nx = source.nx();
    const int ny = source.ny();
    const int longest = std::max(nx, ny);
    std::vector<double> f(static_cast<std::size_t>(longest));
    std::vector<double> out(static_cast<std::size_t>(longest));
    std::vector<double> z(static_cast<std::size_t>(longest) + 1);
    std::vector<int> v(static_cast<std::size_t>(longest));

    std::vector<double> column_pass(source.size());
    const auto src = source.values();
    for (int i = 0; i < nx; ++i) {
        for (int j = 0; j < ny; ++j) {
            f[static_cast<std::size_t>(j)] =
                src[source.index(i, j)] != 0 ? 0.0 : far;
        }
        transform_line(f.data(), out.data(), ny, v.data(), z.data());
        for (int j = 0; j < ny; ++j) {
            column_pass[source.index(i, j)] = out[static_cast<std::size_t>(j)];
        }
    }
    Field2D<std::int64_t> result(nx, ny, source.dx(), source.origin_x(), source.origin_y());
    const auto dst = result.values();
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            f[static_cast<std::size_t>(i)] = column_pass[source.index(i, j)];
        }
        transform_line(f.data(), out.data(), nx, v.data(), z.data());
        for (int i = 0; i < nx; ++i) {
            const double d2 = out[static_cast<std::size_t>(i)];
            dst[source.index(i, j)] =
                d2 >= far ? -1 : static_cast<std::int64_t>(d2);
        }
    }
    return result;
}

namespace {

// 1 where the cell is sea (as mark_base_level finds it), else 0.
Field2D<std::uint8_t> sea_of(const Field2D<double>& ground, const BoundaryConfig& boundary) {
    if (boundary == BoundaryConfig{}) {  // every edge closed
        // No outlet, so no sea and no base level. parse_config refuses such a
        // map; only a Config made in memory can ask for it.
        return Field2D<std::uint8_t>(ground.nx(), ground.ny(), ground.dx(), ground.origin_x(),
                                     ground.origin_y());
    }
    return detail::mark_base_level(ground, boundary).sea;
}

Field2D<double> factor_from_sea(const Field2D<std::uint8_t>& sea, double inland_m,
                                double offshore_m) {
    const double dx = sea.dx();
    const auto sea_values = sea.values();
    Field2D<double> factor(sea.nx(), sea.ny(), dx, sea.origin_x(), sea.origin_y());
    const auto out = factor.values();
    const double width = inland_m + offshore_m;
    if (width == 0.0) {  // no fade, so no distances are needed
        for (std::size_t k = 0; k < out.size(); ++k) {
            out[k] = sea_values[k] != 0 ? 0.0 : 1.0;
        }
        return factor;
    }
    Field2D<std::uint8_t> land(sea.nx(), sea.ny(), dx, sea.origin_x(), sea.origin_y());
    const auto land_values = land.values();
    for (std::size_t k = 0; k < sea_values.size(); ++k) {
        land_values[k] = sea_values[k] == 0 ? 1 : 0;
    }
    const Field2D<std::int64_t> to_sea = squared_distance_to(sea);
    const Field2D<std::int64_t> to_land = squared_distance_to(land);

    for (std::size_t k = 0; k < out.size(); ++k) {
        const bool is_sea = sea_values[k] != 0;
        const std::int64_t d2 = is_sea ? to_land.values()[k] : to_sea.values()[k];
        if (d2 < 0) {  // nothing of the other kind on the map
            out[k] = is_sea ? 0.0 : 1.0;
            continue;
        }
        const double inland = std::sqrt(static_cast<double>(d2)) * dx - dx / 2.0;
        const double s = is_sea ? -inland : inland;
        out[k] = std::clamp((s + offshore_m) / width, 0.0, 1.0);
    }
    return factor;
}

}  // namespace

Field2D<double> make_uplift_factor(const Field2D<double>& ground, const BoundaryConfig& boundary,
                                   const UpliftConfig& uplift) {
    if (!(std::isfinite(uplift.fade_inland_m) && uplift.fade_inland_m >= 0.0 &&
          std::isfinite(uplift.fade_offshore_m) && uplift.fade_offshore_m >= 0.0 &&
          std::isfinite(uplift.fade_inland_m + uplift.fade_offshore_m))) {
        throw std::invalid_argument("uplift: the fade widths must be finite and at least 0");
    }
    return factor_from_sea(sea_of(ground, boundary), uplift.fade_inland_m, uplift.fade_offshore_m);
}

CellRise::CellRise(double rise_m, const Field2D<double>& factor, const DepressionFill& fill)
    : rise_m_(rise_m),
      factor_(factor.values()),
      base_(fill.base_level.values()),
      sea_(fill.sea.values()) {
    if (!factor.empty() && !same_grid(factor, fill.base_level)) {
        throw std::invalid_argument("uplift: the map is on a different grid");
    }
}

}  // namespace lm
