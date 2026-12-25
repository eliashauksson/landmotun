// The valley floors and their gravel in the ground finer than a cell (CHANNELS and THE GRAVEL,
// detail/ground.hpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/math.hpp"
#include "core/rng.hpp"
#include "detail/ground.hpp"
#include "detail_maps.hpp"
#include "detail_rivers.hpp"
#include "detail_shores.hpp"

using Catch::Matchers::WithinAbs;

namespace {

// Floors of this width and this much sediment on every cell. The ground stays.
DetailMap with_floor(DetailMap map, double width_m, double sediment_m = 0.0) {
    map.world.floor_width_m = map.ground;
    map.world.floor_width_m.fill(width_m);
    map.world.sediment.fill(sediment_m);
    for (std::size_t k = 0; k < map.ground.size(); ++k) {
        map.world.bedrock.values()[k] = map.ground.values()[k] - sediment_m;
    }
    return map;
}

DetailMap row_map() { return valley_map({river_path({{1, 12}, {22, 12}})}); }
DetailMap diagonal_map() { return valley_map({river_path({{2, 2}, {22, 22}})}); }

// A place on a part, t of the way along it, and the floor there.
struct OnPart {
    lm::vec2 at;
    lm::vec2 to_left;  // unit vector
    double left;       // half-widths, cells
    double right;

    OnPart(const lm::ChannelPart& part, double t)
        : at(part.start + t * (part.end - part.start)),
          to_left(lm::normalize(
              lm::vec2{part.start.y - part.end.y, part.end.x - part.start.x})),
          left(lm::mix(part.start_left, part.end_left, t)),
          right(lm::mix(part.start_right, part.end_right, t)) {}

    double half(double side) const { return side > 0.0 ? left : right; }
    // So many cells to the left where side is 1, to the right where it is -1.
    lm::vec2 beside(double side, double away) const { return at + (side * away) * to_left; }
};

// The parts whose middles are at least 5 cells from the map's edges.
std::vector<lm::ChannelPart> inner_parts(const DetailMap& map) {
    std::vector<lm::ChannelPart> inner;
    for (const lm::ChannelPart& part : parts_of(map)) {
        const lm::vec2 at = OnPart(part, 0.5).at;
        if (std::min(at.x, at.y) >= 5.0 && at.x <= map.ground.nx() - 6.0 &&
            at.y <= map.ground.ny() - 6.0) {
            inner.push_back(part);
        }
    }
    return inner;
}

}  // namespace

TEST_CASE("a valley's floor is as wide as the stored width", "[detail][floors]") {
    constexpr double step = 0.001;  // cells
    for (const DetailMap& valley : {row_map(), diagonal_map()}) {
        for (const double width_m : {30.0, 80.0, 150.0}) {
            const DetailMap map = with_floor(valley, width_m);
            const lm::Channels channels(map.source(), {0, 0}, {23, 23});
            const std::vector<lm::ChannelPart> parts = inner_parts(map);
            REQUIRE(parts.size() >= 40);
            double sum_m = 0.0;
            for (const lm::ChannelPart& part : parts) {
                const OnPart middle(part, 0.5);
                double drawn = 0.0;
                for (const double side : {-1.0, 1.0}) {
                    int steps = 0;
                    const auto on_floor = [&](int k) {
                        const lm::vec2 at = middle.beside(side, k * step);
                        const lm::ChannelPull pull = channels.at(at.x, at.y);
                        return pull.near && pull.beyond_floor == 0.0;
                    };
                    while (steps < 5000 && on_floor(steps + 1)) {
                        ++steps;
                    }
                    drawn += steps * step;
                }
                const double over_m = drawn * map.ground.dx() - width_m;
                CAPTURE(width_m, middle.at.x, middle.at.y, over_m);
                REQUIRE(over_m >= -2.0 * step * map.ground.dx());
                REQUIRE(over_m <= 0.10 * width_m);
                sum_m += over_m;
            }
            CAPTURE(width_m);
            CHECK(sum_m / static_cast<double>(parts.size()) <= 0.03 * width_m);
        }
    }
}

TEST_CASE("the ground on a floor is level with the bed and rises beyond it",
          "[detail][floors]") {
    for (const DetailMap& valley : {row_map(), diagonal_map()}) {
        for (const double width_m : {30.0, 80.0, 150.0}) {
            const DetailMap map = with_floor(valley, width_m);
            const lm::DetailGround surface = over_map(map, -1);  // without octaves
            for (const lm::ChannelPart& part : inner_parts(map)) {
                const OnPart middle(part, 0.5);
                const double bed_m = (part.start_bed_m + part.end_bed_m) / 2.0;
                for (const double side : {-1.0, 1.0}) {
                    const double half = middle.half(side);
                    const auto above_bed_m = [&](double away) {
                        const lm::vec2 at = middle.beside(side, away);
                        return surface.channel_ground(at.x, at.y) - bed_m;
                    };
                    CAPTURE(width_m, middle.at.x, middle.at.y, side, half);
                    REQUIRE(std::abs(above_bed_m(half / 2.0)) < 0.5);
                    REQUIRE(above_bed_m(half + lm::floor_wall(half, part.half_width) / 2.0) >
                            1.0);
                }
            }
        }
    }
}

TEST_CASE("the valley's sides beside a floor are taken at the ends of its walls",
          "[detail][floors]") {
    for (const DetailMap& valley : {row_map(), diagonal_map()}) {
        for (const double width_m : {30.0, 80.0, 150.0}) {
            const DetailMap map = with_floor(valley, width_m);
            const lm::DetailGround smooth = over_map(map, -1);  // without octaves
            for (const lm::ChannelPart& part : inner_parts(map)) {
                for (const double t : {0.0, 1.0}) {
                    const OnPart end(part, t);
                    const auto wall_m = [&](double side) {
                        const double half = end.half(side);
                        const double wall = 0.3 + std::min(half - part.half_width, 0.7);
                        const lm::vec2 at = end.beside(side, half + wall);
                        return smooth.free_ground(at.x, at.y);
                    };
                    const double bed_m = t == 0.0 ? part.start_bed_m : part.end_bed_m;
                    const double rise_m = t == 0.0 ? part.start_rise_m : part.end_rise_m;
                    CAPTURE(width_m, end.at.x, end.at.y);
                    REQUIRE(rise_m > 0.0);
                    REQUIRE_THAT(rise_m,
                                 WithinAbs(std::min(wall_m(1.0), wall_m(-1.0)) - bed_m, 1e-9));
                }
            }
        }
    }
}

TEST_CASE("a floor keeps a little of the noise and no hollow below the bed",
          "[detail][floors]") {
    const DetailMap map = with_floor(row_map(), 150.0);
    const lm::DetailGround smooth = over_map(map, -1);  // without octaves
    const lm::DetailGround rough = over_map(map, -5);
    const lm::Channels channels(map.source(), {0, 0}, {23, 23});
    int raised = 0;
    int kept_level = 0;
    for (const lm::ChannelPart& part : inner_parts(map)) {
        const OnPart middle(part, 0.5);
        for (const double side : {-1.0, 1.0}) {
            // From where the noise is as strong as it gets on a floor to the floor's edge.
            for (double away = part.half_width + 0.15; away < middle.half(side); away += 0.05) {
                const lm::vec2 at = middle.beside(side, away);
                if (channels.at(at.x, at.y).beyond_floor > 0.0) {
                    continue;
                }
                const double noise_m =
                    rough.free_ground(at.x, at.y) - smooth.free_ground(at.x, at.y);
                CAPTURE(at.x, at.y, noise_m);
                REQUIRE_THAT(rough.channel_ground(at.x, at.y) - smooth.channel_ground(at.x, at.y),
                             WithinAbs(0.3 * std::max(noise_m, 0.0), 1e-9));
                raised += noise_m > 0.1 ? 1 : 0;
                kept_level += noise_m < -0.1 ? 1 : 0;
            }
        }
    }
    CHECK(raised > 0);
    CHECK(kept_level > 0);
}

TEST_CASE("without rain the ground has no step past a river's ends", "[detail][floors]") {
    DetailMap map = with_floor(row_map(), 150.0);
    map.rivers->rain_m_per_yr = 0.0;
    REQUIRE(map.source().discharge_per_m2 == 0.0);
    const std::vector<lm::ChannelPart> parts = parts_of(map);
    REQUIRE(!parts.empty());
    REQUIRE(parts.front().half_width == 0.0);
    // Seeds that shift the floor to the one side and to the other.
    for (std::uint64_t seed = 1; seed <= 40; ++seed) {
        map.world.seed = seed;
        const lm::DetailGround surface = over_map(map, -4);
        for (double away = 0.05; away < 1.0; away += 0.05) {
            for (const double u : {parts.front().start.x - away, parts.back().end.x + away}) {
                CAPTURE(seed, u);
                REQUIRE(std::abs(surface.channel_ground(u, 12.0 + 1e-7) -
                                 surface.channel_ground(u, 12.0 - 1e-7)) < 1e-3);
            }
        }
    }
}

TEST_CASE("a floor's left and right add up to its width, beside the same river",
          "[detail][floors]") {
    for (const auto& [name, bare] : channel_maps()) {
        CAPTURE(name);
        const DetailMap map = with_floors(bare);
        const std::vector<lm::ChannelPart> parts = parts_of(map);
        const std::vector<lm::ChannelPart> without = parts_of(bare);
        REQUIRE(parts.size() == without.size());
        const lm::DetailSource source = map.source();
        const lm::Field2D<double> water = map.water();
        const auto receiver_of = [&](std::size_t k) {
            return static_cast<std::size_t>(map.rivers->routing.receiver.values()[k]);
        };
        // F and g of a cell, and whether a cell's river runs on from its centre.
        const auto half_floor = [&](std::size_t k) {
            return std::min(map.world.floor_width_m.values()[k] / map.ground.dx() / 2.0, 5.0);
        };
        const auto cover = [&](std::size_t k) {
            return std::min(map.world.sediment.values()[k] / 0.3, 1.0);
        };
        const auto runs_on = [&](std::size_t k) {
            const lm::CellIndex from = lm::cell_of(source, k);
            const lm::CellIndex to = lm::cell_of(source, receiver_of(k));
            return (lm::river_link_byte(to.i - from.i, to.j - from.j,
                                        water.values()[k], water.values()[receiver_of(k)]) &
                    lm::river_source_bit) != 0;
        };
        std::size_t n = 0;  // the next piece's first part
        for (std::size_t c = 0; c < map.ground.size(); ++c) {
            const std::size_t r = receiver_of(c);
            if (map.rivers->drainage.area_m2.values()[c] < lm::channel_least_area_m2 ||
                !runs_on(c) || water.values()[r] != 0.0) {
                continue;
            }
            const std::size_t next = receiver_of(r);
            const bool goes_on = runs_on(r) && water.values()[next] == 0.0;
            // What a cell has goes along the piece like this.
            const auto along = [&](const auto& of, double t) {
                const double from = (of(c) + of(r)) / 2.0;
                const double bend = of(r);
                const double to = goes_on ? (bend + of(next)) / 2.0 : bend;
                return (1.0 - t) * (1.0 - t) * from + 2.0 * t * (1.0 - t) * bend + t * t * to;
            };
            REQUIRE(n + lm::river_line_parts <= parts.size());
            for (int k = 0; k < lm::river_line_parts; ++k, ++n) {
                const lm::ChannelPart& part = parts[n];
                CAPTURE(c, k);
                const auto check = [&](int end, double left, double right, double gravel) {
                    const double t = static_cast<double>(end) / lm::river_line_parts;
                    REQUIRE_THAT(left + right,
                                 WithinAbs(2.0 * std::max(along(half_floor, t), part.half_width),
                                           1e-12));
                    REQUIRE_THAT(gravel, WithinAbs(along(cover, t), 1e-12));
                    REQUIRE(left >= part.half_width);
                    REQUIRE(right >= part.half_width);
                };
                check(k, part.start_left, part.start_right, part.start_gravel);
                check(k + 1, part.end_left, part.end_right, part.end_gravel);
                REQUIRE(part.start == without[n].start);
                REQUIRE(part.end == without[n].end);
                REQUIRE(part.start_bed_m == without[n].start_bed_m);
                REQUIRE(part.end_bed_m == without[n].end_bed_m);
                REQUIRE(without[n].start_left == part.half_width);
                REQUIRE(without[n].start_right == part.half_width);
            }
        }
        CHECK(n == parts.size());
    }
    // The river does not keep to the middle.
    CHECK(std::ranges::any_of(parts_of(with_floor(row_map(), 80.0)),
                              [](const lm::ChannelPart& part) {
                                  return std::abs(part.start_left - part.start_right) >
                                         0.3 * 0.8;
                              }));
}

TEST_CASE("floors of width 0 leave the ground as a world without floors has it",
          "[detail][floors]") {
    for (const auto& [name, bare] : channel_maps()) {
        CAPTURE(name);
        DetailMap zeros = bare;
        zeros.world.floor_width_m = bare.ground;
        zeros.world.floor_width_m.fill(0.0);
        const lm::DetailGround without = over_map(bare, -4);
        const lm::DetailGround with = over_map(zeros, -4);
        lm::Xoshiro256ss rng(51);
        for (int k = 0; k < 4000; ++k) {
            const lm::vec2 at = random_place(bare, rng);
            CAPTURE(at.x, at.y);
            // Not the gravel, which lies up to gravel_edge beside a channel without a floor too.
            REQUIRE(same_ground(with.at(at.x, at.y), without.at(at.x, at.y)));
        }
    }
}

TEST_CASE("the widest floors are 10 cells wide and found from every cell in reach",
          "[detail][floors]") {
    const DetailMap map = with_floor(row_map(), 1200.0);
    const lm::DetailSource source = map.source();
    for (int i = 8; i <= 15; ++i) {
        for (const double side : {-1.0, 1.0}) {
            const auto pull = [&](double away) {
                const double v = 12.0 + side * away;
                const lm::CellIndex cell{i, lm::nearest_cell(v)};
                return lm::Channels(source, cell, cell).at(i, v);
            };
            CAPTURE(i, side);
            CHECK(pull(4.99).near);
            CHECK(pull(4.99).beyond_floor == 0.0);
            CHECK(pull(5.01).near);
            CHECK(pull(5.01).beyond_floor > 0.0);
            CHECK(pull(5.98).near);
            CHECK(!pull(6.01).near);
        }
    }
}

TEST_CASE("gravel lies on a floor by its sediment and thins towards the edge",
          "[detail][floors]") {
    const DetailMap map = with_floor(row_map(), 80.0, 0.15);
    const lm::DetailGround surface = over_map(map, -1);  // without octaves, so without patches
    const std::vector<lm::ChannelPart> parts = inner_parts(map);
    const auto gravel = [&surface](lm::vec2 at) { return surface.gravel(at.x, at.y); };
    double sum = 0.0;
    int places = 0;
    for (const lm::ChannelPart& part : parts) {
        const OnPart middle(part, 0.5);
        for (const double side : {-1.0, 1.0}) {
            CAPTURE(middle.at.x, middle.at.y, side);
            const lm::vec2 edge = middle.beside(side, part.half_width);
            REQUIRE_THAT(gravel(edge), WithinAbs(0.425, 1e-9));
            REQUIRE(surface.at(edge.x, edge.y).gravel == gravel(edge));
            REQUIRE(gravel(middle.beside(side, middle.half(side) + 0.06)) == 0.0);
            // At even steps, so that each side counts by its width.
            constexpr double step = 0.001;
            for (double away = part.half_width + step / 2.0; away < middle.half(side);
                 away += step) {
                sum += gravel(middle.beside(side, away));
                ++places;
            }
        }
    }
    CHECK_THAT(sum / places, WithinAbs(0.2975, 0.02));

    const std::size_t cell = map.ground.index(12, 12);
    CHECK_THAT(lm::cell_gravel(map.source(), cell), WithinAbs(0.238, 1e-12));
    // Full from 0.3 m on.
    const lm::vec2 at = OnPart(parts.front(), 0.5).beside(1.0, 0.1);
    for (const double sediment_m : {0.3, 3.0}) {
        const DetailMap full = with_floor(row_map(), 80.0, sediment_m);
        CHECK_THAT(lm::cell_gravel(full.source(), cell), WithinAbs(2.0 * 0.238, 1e-12));
        CHECK_THAT(over_map(full, -1).gravel(at.x, at.y), WithinAbs(2.0 * gravel(at), 1e-12));
    }
    CHECK(gravel(at) > 0.0);
}

TEST_CASE("no gravel without sediment, without floors or under water", "[detail][floors]") {
    DetailMap no_floors = with_floor(row_map(), 80.0, 0.3);
    no_floors.world.floor_width_m = {};
    for (const DetailMap& map : {with_floor(row_map(), 80.0, 0.0), no_floors}) {
        const lm::DetailGround surface = over_map(map, -4);
        for (const lm::ChannelPart& part : parts_of(map)) {
            const OnPart middle(part, 0.5);
            for (const double away : {-0.3, -0.05, 0.0, 0.05, 0.3}) {
                const lm::vec2 at = middle.beside(1.0, away);
                REQUIRE(surface.at(at.x, at.y).gravel == 0.0);
            }
        }
        for (std::size_t k = 0; k < map.ground.size(); ++k) {
            REQUIRE(lm::cell_gravel(map.source(), k) == 0.0);
        }
    }
    CHECK(lm::cell_gravels(no_floors.source()).empty());

    const DetailMap lake = with_floor(outlet_map(), 80.0, 0.3);
    const lm::DetailSource source = lake.source();
    const lm::Field2D<double> gravels = lm::cell_gravels(source);
    REQUIRE(gravels.size() == lake.ground.size());
    int wet = 0;
    int river = 0;
    for (int j = 0; j < lake.ground.ny(); ++j) {
        for (int i = 0; i < lake.ground.nx(); ++i) {
            CAPTURE(i, j);
            REQUIRE(gravels(i, j) == lm::cell_gravel(source, lake.ground.index(i, j)));
            if (lake.water_at(i, j) != 0.0) {
                ++wet;
                REQUIRE(gravels(i, j) == 0.0);
            } else if (lake.rivers->drainage.area_m2(i, j) >= lm::channel_least_area_m2) {
                ++river;
                REQUIRE(gravels(i, j) > 0.0);
            }
        }
    }
    CHECK(wet == 42);
    CHECK(river >= 12);
}

TEST_CASE("gravel lies in patches and frays at the floor's edge", "[detail][floors]") {
    const DetailMap map = with_floor(row_map(), 80.0, 0.3);
    const lm::DetailGround surface = over_map(map, -5);
    int places = 0;
    int bare = 0;
    int covered = 0;
    int past_the_edge = 0;
    for (const lm::ChannelPart& part : inner_parts(map)) {
        for (int k = 0; k < 8; ++k) {
            const OnPart place(part, (k + 0.5) / 8.0);
            for (const double side : {-1.0, 1.0}) {
                const double half = place.half(side);
                if (half < 0.2) {
                    continue;
                }
                const auto gravel = [&](double away) {
                    const lm::vec2 at = place.beside(side, away);
                    return surface.gravel(at.x, at.y);
                };
                // Without noise it would be 0.063 at all of these.
                const double near_edge = gravel(lm::mix(part.half_width, half, 0.9));
                ++places;
                bare += near_edge < 0.02 ? 1 : 0;
                covered += near_edge > 0.2 ? 1 : 0;
                past_the_edge += gravel(half + 0.03) > 0.0 ? 1 : 0;
                CAPTURE(place.at.x, place.at.y, side);
                REQUIRE(gravel(half + 0.0601) < 0.001);
            }
        }
    }
    CHECK(places > 300);
    CHECK(bare > 10);
    CHECK(covered > 10);
    CHECK(past_the_edge > 10);
}

TEST_CASE("the cells' gravel lies on the ground's own grid, and floors on another are refused",
          "[detail][floors]") {
    // The row map moved away from the origin.
    const auto moved = [](const lm::Field2D<double>& field) {
        lm::Field2D<double> there(field.nx(), field.ny(), field.dx(), 1000.0, 2000.0);
        std::ranges::copy(field.values(), there.values().begin());
        return there;
    };
    const DetailMap map = with_floor(row_map(), 80.0, 0.3);
    lm::DetailSource source = map.source();
    const lm::Field2D<double> ground = moved(map.ground);
    source.ground = &ground;
    CHECK(lm::same_grid(lm::cell_gravels(source), ground));

    DetailMap other = map;
    other.world.floor_width_m = moved(map.world.floor_width_m);
    CHECK_THROWS_AS(other.source(), std::invalid_argument);
}
