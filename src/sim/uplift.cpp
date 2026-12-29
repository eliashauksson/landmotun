#include "sim/uplift.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <vector>

#include "core/parallel.hpp"
#include "core/sea_level.hpp"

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

// 1 where the cell is sea (as mark_base_level finds it) at time 0, else 0.
Field2D<std::uint8_t> sea_of(const Field2D<double>& ground, const BoundaryConfig& boundary) {
    if (boundary == BoundaryConfig{}) {  // every edge closed
        // No outlet, so no sea and no base level. parse_config refuses such a
        // map; only a Config made in memory can ask for it.
        return Field2D<std::uint8_t>(ground.nx(), ground.ny(), ground.dx(), ground.origin_x(),
                                     ground.origin_y());
    }
    return detail::mark_base_level(ground, boundary, sea_level_m).sea;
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

// The cell that stands at a place of a line of cells with `reach` mirrored ones before it and
// after it (THE BROAD PATTERN).
std::size_t mirrored(std::size_t place, std::size_t reach, std::size_t cells) {
    const auto n = static_cast<std::ptrdiff_t>(cells);
    std::ptrdiff_t p =
        (static_cast<std::ptrdiff_t>(place) - static_cast<std::ptrdiff_t>(reach)) % (2 * n);
    if (p < 0) {
        p += 2 * n;
    }
    return static_cast<std::size_t>(p < n ? p : 2 * n - 1 - p);
}

// The w of THE BROAD PATTERN, w[0] to w[r], already divided by their total. wide_m is the
// width of a block.
std::vector<double> smoothing_weights(double used_m, double wide_m) {
    std::vector<double> w{1.0};
    const int reach = static_cast<int>(std::floor(3.0 * used_m / wide_m));
    double beside = 0.0;
    for (int d = 1; d <= reach; ++d) {
        const double q = static_cast<double>(d) * wide_m / used_m;
        w.push_back(std::exp(-0.5 * (q * q)));
        beside += w.back();
    }
    const double total = w[0] + 2.0 * beside;
    for (double& weight : w) {
        weight /= total;
    }
    return w;
}

// A LANE is a value of each of `count` lines beside each other; the lanes of the cells or
// blocks of a line are `step` values apart.

// The c of `line`: out becomes the lane of the block of m cells that starts at first.
void mean_of_block(const double* first, std::size_t step, std::size_t count, std::size_t m,
                   double* out) {
    if (m == 1) {
        std::copy_n(first, count, out);
        return;
    }
    std::fill_n(out, count, 0.0);
    for (std::size_t k = 0; k < m / 2; ++k) {
        const double* const before = first + k * step;
        const double* const after = first + (m - 1 - k) * step;
        for (std::size_t i = 0; i < count; ++i) {
            out[i] += before[i] + after[i];
        }
    }
    const double* const middle = first + (m / 2) * step;
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = (m % 2 == 1 ? out[i] + middle[i] : out[i]) / static_cast<double>(m);
    }
}

// The s of `line` for the lane at middle.
void add_lines(const double* middle, std::size_t step, std::size_t count,
               const std::vector<double>& w, double* out) {
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = w[0] * middle[i];
    }
    for (std::size_t d = 1; d < w.size(); ++d) {
        const double weight = w[d];
        const double* const before = middle - d * step;
        const double* const after = middle + d * step;
        for (std::size_t i = 0; i < count; ++i) {
            out[i] += weight * (before[i] + after[i]);
        }
    }
}

// The `cell` of `line`, for cell o of a block of m cells: s is the lane of its block.
void between_blocks(const double* s, std::size_t step, std::size_t count, std::size_t m,
                    std::size_t o, double* out) {
    const std::size_t t = 2 * o + 1;
    if (t == m) {  // the block's centre; always so for m = 1
        std::copy_n(s, count, out);
        return;
    }
    const double* const beside = t < m ? s - step : s + step;
    const double far_share =
        static_cast<double>(t < m ? m - t : t - m) / static_cast<double>(2 * m);
    const double near_share = 1.0 - far_share;
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = near_share * s[i] + far_share * beside[i];
    }
}

// Each cell becomes the `cell` of its row, smoothed in blocks of m cells.
void smooth_rows(Field2D<double>& field, const std::vector<double>& w, std::size_t m) {
    const auto nx = static_cast<std::size_t>(field.nx());
    const std::size_t blocks = nx / m;
    const std::size_t reach = w.size() - 1;
    const auto values = field.values();
    parallel_for(static_cast<std::size_t>(field.ny()), 16, [&](std::size_t begin, std::size_t end) {
        std::vector<double> mean(blocks);
        std::vector<double> padded(blocks + 2 * reach);  // the means with the mirrored ones
        std::vector<double> smooth(blocks + 2);          // with one mirrored block at each end
        for (std::size_t j = begin; j < end; ++j) {
            double* const row = values.data() + j * nx;
            for (std::size_t b = 0; b < blocks; ++b) {
                mean_of_block(row + b * m, 1, 1, m, &mean[b]);
            }
            for (std::size_t p = 0; p < padded.size(); ++p) {
                padded[p] = mean[mirrored(p, reach, blocks)];
            }
            add_lines(padded.data() + reach, 1, blocks, w, smooth.data() + 1);
            smooth.front() = smooth[1];
            smooth.back() = smooth[blocks];
            for (std::size_t b = 0; b < blocks; ++b) {
                for (std::size_t o = 0; o < m; ++o) {
                    between_blocks(&smooth[b + 1], 1, 1, m, o, row + b * m + o);
                }
            }
        }
    });
}

// Each cell becomes the `cell` of its column. Columns beside each other are copied into a
// strip of their own first: along the columns of a large map nearly every read would miss
// the cache. Narrow ones, so that a strip as long as the reach stays in it too.
void smooth_columns(Field2D<double>& field, const std::vector<double>& w, std::size_t m) {
    constexpr std::size_t wide = 16;
    const auto nx = static_cast<std::size_t>(field.nx());
    const std::size_t blocks = static_cast<std::size_t>(field.ny()) / m;
    const std::size_t reach = w.size() - 1;
    const auto values = field.values();
    parallel_for(nx, wide, [&](std::size_t begin, std::size_t end) {
        const std::size_t columns = end - begin;
        std::vector<double> mean(blocks * wide);
        std::vector<double> strip((blocks + 2 * reach) * wide);  // with the mirrored blocks
        std::vector<double> smooth((blocks + 2) * wide);  // with one mirrored at each end
        for (std::size_t b = 0; b < blocks; ++b) {
            mean_of_block(values.data() + b * m * nx + begin, nx, columns, m,
                          mean.data() + b * wide);
        }
        for (std::size_t p = 0; p < blocks + 2 * reach; ++p) {
            std::copy_n(mean.data() + mirrored(p, reach, blocks) * wide, wide,
                        strip.data() + p * wide);
        }
        for (std::size_t b = 0; b < blocks; ++b) {
            add_lines(strip.data() + (b + reach) * wide, wide, wide, w,
                      smooth.data() + (b + 1) * wide);
        }
        std::copy_n(smooth.data() + wide, wide, smooth.data());
        std::copy_n(smooth.data() + blocks * wide, wide, smooth.data() + (blocks + 1) * wide);
        for (std::size_t b = 0; b < blocks; ++b) {
            for (std::size_t o = 0; o < m; ++o) {
                between_blocks(smooth.data() + (b + 1) * wide, wide, columns, m, o,
                               values.data() + (b * m + o) * nx + begin);
            }
        }
    });
}

Field2D<double> broad_pattern(const Field2D<double>& ground, const UpliftConfig& uplift) {
    if (!(std::isfinite(uplift.smoothing_m) && uplift.smoothing_m >= 0.0)) {
        throw std::invalid_argument("uplift: the smoothing must be finite and at least 0");
    }
    if (!(std::isfinite(uplift.full_rise_height_m) && uplift.full_rise_height_m > 0.0 &&
          std::isfinite(uplift.full_sinking_depth_m) && uplift.full_sinking_depth_m > 0.0)) {
        throw std::invalid_argument(
            "uplift: the full rise height and the full sinking depth must be finite and above 0");
    }
    for (const double z : ground.values()) {
        if (!std::isfinite(z)) {
            throw std::invalid_argument("uplift: the ground must be finite");
        }
    }
    Field2D<double> factor = smoothed_ground(ground, uplift.smoothing_m);
    for (double& value : factor.values()) {
        const double s = value;
        value = s >= 0.0 ? std::min(s / uplift.full_rise_height_m, 1.0)
                         : uplift.sinking_share * std::max(s / uplift.full_sinking_depth_m, -1.0);
    }
    return factor;
}

// THE HOLLOWS: ground that starts at or below the sea's level but is not sea doesn't sink.
void hold_hollows(Field2D<double>& factor, const Field2D<double>& ground,
                  const Field2D<std::uint8_t>& sea) {
    const auto f = factor.values();
    for (std::size_t k = 0; k < f.size(); ++k) {
        if (ground.values()[k] <= sea_level_m && sea.values()[k] == 0) {
            f[k] = std::max(f[k], 0.0);
        }
    }
}

}  // namespace

int smoothing_block(int nx, int ny, double dx, double used_m) {
    const int common = std::gcd(nx, ny);
    for (int m = common; m > 1; --m) {
        if (common % m == 0 && static_cast<double>(m) * dx * smoothing_blocks <= used_m) {
            return m;
        }
    }
    return 1;
}

Field2D<double> smoothed_ground(const Field2D<double>& ground, double smoothing_m) {
    const double longer_side_m =
        static_cast<double>(std::max(ground.nx(), ground.ny())) * ground.dx();
    const double used_m = std::min(smoothing_m, longer_side_m);
    const int block = smoothing_block(ground.nx(), ground.ny(), ground.dx(), used_m);
    const auto m = static_cast<std::size_t>(block);
    const std::vector<double> w =
        smoothing_weights(used_m, static_cast<double>(block) * ground.dx());
    Field2D<double> rows_first = ground;
    smooth_rows(rows_first, w, m);
    smooth_columns(rows_first, w, m);
    Field2D<double> columns_first = ground;
    smooth_columns(columns_first, w, m);
    smooth_rows(columns_first, w, m);
    const auto a = rows_first.values();
    const auto b = columns_first.values();
    for (std::size_t k = 0; k < a.size(); ++k) {
        a[k] = 0.5 * (a[k] + b[k]);
    }
    return rows_first;
}

Field2D<double> make_uplift_factor(const Field2D<double>& ground, const BoundaryConfig& boundary,
                                   const UpliftConfig& uplift) {
    if (!(uplift.sinking_share >= 0.0 && uplift.sinking_share <= 1.0)) {  // also refuses NaN
        throw std::invalid_argument("uplift: the sinking share must be 0 to 1");
    }
    if (uplift.sinks()) {
        Field2D<double> factor = broad_pattern(ground, uplift);
        hold_hollows(factor, ground, sea_of(ground, boundary));
        return factor;
    }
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
