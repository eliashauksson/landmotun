// The river channels in the ground finer than a cell (CHANNELS, detail/ground.hpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/math.hpp"
#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "detail_maps.hpp"
#include "detail_rivers.hpp"
#include "detail_shores.hpp"

using Catch::Matchers::WithinAbs;

namespace {

bool same_point(const lm::GroundPoint& a, const lm::GroundPoint& b) {
    return same_ground(a, b) && a.gravel == b.gravel;
}

lm::vec2 along(const lm::ChannelPart& part, double t) {
    return part.start + t * (part.end - part.start);
}

// How far beyond the edge of the nearest channel a point is.
double beyond_channels(const std::vector<lm::ChannelPart>& parts, lm::vec2 at) {
    double least = 1e9;
    for (const lm::ChannelPart& part : parts) {
        least = std::min(least, lm::beyond_edge(part, at));
    }
    return least;
}

// A map with receivers whose areas are all below the least with a channel.
DetailMap without_channels(DetailMap map) {
    for (double& area_m2 : map.rivers->drainage.area_m2.values()) {
        area_m2 = std::min(area_m2, std::nextafter(lm::channel_least_area_m2, 0.0));
    }
    return map;
}

constexpr int points_per_part = 33;

}  // namespace

TEST_CASE("without a large enough river the ground is the free ground", "[detail][channels]") {
    std::vector<DetailMap> maps;
    for (DetailMap map : {rough_map(24, 24, 100.0), wet_map(24, 24, 100.0)}) {
        put_rivers(map, {river_path({{1, 12}, {22, 12}}), river_path({{13, 1}, {13, 12}})}, 4e6);
        maps.push_back(std::move(map));
    }
    maps.push_back(routed_map(10000.0));
    for (const DetailMap& map : maps) {
        const DetailMap small = without_channels(map);
        const lm::DetailGround with = over_map(map, -4);
        const lm::DetailGround below = over_map(small, -4);
        lm::Xoshiro256ss rng(31);
        int moved = 0;
        for (int k = 0; k < 4000; ++k) {
            const lm::vec2 at = random_place(map, rng);
            REQUIRE(below.channel_ground(at.x, at.y) == below.free_ground(at.x, at.y));
            moved += same_point(with.at(at.x, at.y), below.at(at.x, at.y)) ? 0 : 1;
        }
        CHECK(parts_of(small).empty());
        CHECK(moved > 100);
    }
}

TEST_CASE("a river's bed never rises downstream", "[detail][channels]") {
    for (const auto& [name, map] : channel_and_floor_maps()) {
        CAPTURE(name, map.world.floor_width_m.empty());
        // Simulated beds may rise by what the fill leaves.
        const double most_m = name == "routed" ? 1e-3 : 1e-9;
        const std::vector<lm::ChannelPart> parts = parts_of(map);
        CHECK(parts.size() >= 40);
        int held = 0;
        for (const int level : {-1, -5}) {
            const lm::DetailGround surface = over_map(map, level);
            for (const lm::ChannelPart& part : parts) {
                REQUIRE(part.end_bed_m <= part.start_bed_m + most_m);
                double before_m = 0.0;
                for (int k = 0; k < points_per_part; ++k) {
                    const lm::vec2 at = along(part, static_cast<double>(k) / (points_per_part - 1));
                    const double bed_m = surface.channel_ground(at.x, at.y);
                    // Where the channel meets water, the shore is held up to the water level.
                    held += surface.at(at.x, at.y).ground_m != bed_m ? 1 : 0;
                    if (k > 0) {
                        REQUIRE(bed_m <= before_m + most_m);
                    }
                    before_m = bed_m;
                }
            }
        }
        if (name != "outlet" && name != "mouth" && name != "routed") {
            CHECK(held == 0);
        }
    }
}

TEST_CASE("on a river's line the ground is its bed", "[detail][channels]") {
    for (const auto& [name, map] : channel_and_floor_maps()) {
        CAPTURE(name, map.world.floor_width_m.empty());
        const lm::DetailGround surface = over_map(map, -4);
        int points = 0;
        int equal = 0;
        for (const lm::ChannelPart& part : parts_of(map)) {
            for (int k = 0; k < points_per_part; ++k) {
                const double t = static_cast<double>(k) / (points_per_part - 1);
                const lm::vec2 at = along(part, t);
                const double want_m = lm::mix(part.start_bed_m, part.end_bed_m, t) -
                                      lm::channel_middle_depth * part.depth_m;
                const double bed_m = surface.channel_ground(at.x, at.y);
                REQUIRE(bed_m <= want_m + 1e-9);
                ++points;
                equal += bed_m >= want_m - 1e-9 ? 1 : 0;
            }
        }
        INFO(equal << " of " << points);
        // In a wide channel the parts downstream are within its width, and lower.
        if (name != "wide") {
            CHECK(equal >= 0.9 * points);
        }
    }
}

TEST_CASE("beside its river a valley rises from the bed to the free ground",
          "[detail][channels]") {
    const DetailMap map = valley_map({river_path({{1, 12}, {22, 12}})});
    const lm::DetailGround smooth = over_map(map, -1);  // without octaves
    const lm::DetailGround rough = over_map(map, -5);
    const std::vector<lm::ChannelPart> parts = parts_of(map);
    int outside = 0;
    int within = 0;
    for (const double u : {6.1, 9.4, 12.0, 15.3}) {  // not where pieces meet
        const auto part = std::ranges::find_if(
            parts, [u](const lm::ChannelPart& p) { return p.start.x <= u && u <= p.end.x; });
        REQUIRE(part != parts.end());
        const double bed_m = lm::mix(part->start_bed_m, part->end_bed_m,
                                     (u - part->start.x) / (part->end.x - part->start.x));
        for (const double side : {-1.0, 1.0}) {
            double before_m = 0.0;
            for (double beyond = 0.0; beyond < 1.2; beyond += 1.0 / 128.0) {
                const double v = 12.0 + side * (part->half_width + beyond);
                CAPTURE(u, v);
                if (beyond_channels(parts, {u, v}) >= lm::channel_reach) {
                    ++outside;
                    REQUIRE(rough.channel_ground(u, v) == rough.free_ground(u, v));
                    continue;
                }
                ++within;
                const double above_m = smooth.channel_ground(u, v) - bed_m;
                REQUIRE(above_m >= before_m - 1e-9);
                before_m = above_m;
            }
            CHECK(before_m > 9.0);  // of 30 m a cell
        }
    }
    CHECK(outside > 150);
    CHECK(within > 300);
}

TEST_CASE("a deep valley along the diagonal has neither hollows nor fins", "[detail][channels]") {
    const DetailMap map = gorge_map();
    const lm::DetailGround surface = over_map(map, -5);
    const std::vector<lm::ChannelPart> parts = parts_of(map);
    // The free ground passes through the river's cells, with no pit at them.
    for (int i = 6; i < 18; ++i) {
        REQUIRE_THAT(surface.free_ground(i, i), WithinAbs(map.ground(i, i), 0.05));
    }
    int points = 0;
    for (const lm::ChannelPart& part : parts) {
        const lm::vec2 line = part.end - part.start;
        const lm::vec2 normal = lm::normalize(lm::vec2{-line.y, line.x});
        for (const double beyond : {-0.3, -0.1, 0.1, 0.3}) {
            const double away = beyond + std::copysign(part.half_width, beyond);
            double before_m = 0.0;
            for (int k = 0; k <= 8; ++k) {
                const double t = k / 8.0;
                const lm::vec2 at = along(part, t) + away * normal;
                const double above_bed_m = surface.channel_ground(at.x, at.y) -
                                           lm::mix(part.start_bed_m, part.end_bed_m, t);
                CAPTURE(at.x, at.y, beyond);
                REQUIRE(above_bed_m >= -0.5);
                if (k > 0) {
                    REQUIRE(std::abs(above_bed_m - before_m) < 1.0);
                }
                before_m = above_bed_m;
                ++points;
            }
        }
    }
    CHECK(points > 2000);
}

TEST_CASE("a river on a plain gets no banks", "[detail][channels]") {
    lm::Field2D<double> level(24, 24, 100.0);
    level.fill(50.0);
    DetailMap map = dry_map(std::move(level));
    put_rivers(map, {river_path({{1, 8}, {10, 8}, {22, 20}})}, 4e6);
    const lm::DetailGround surface = over_map(map, -5);
    const std::vector<lm::ChannelPart> parts = parts_of(map);
    lm::Xoshiro256ss rng(34);
    int near = 0;
    for (int k = 0; k < 40000; ++k) {
        const lm::vec2 at = random_place(map, rng);
        if (beyond_channels(parts, at) < lm::channel_reach) {
            ++near;
            REQUIRE(surface.channel_ground(at.x, at.y) <=
                    std::max(surface.free_ground(at.x, at.y), 50.0) + 1e-9);
        }
    }
    CHECK(near > 1000);
}

TEST_CASE("the noise goes on beside a river and digs no hollow there", "[detail][channels]") {
    lm::Field2D<double> level(24, 24, 100.0);
    level.fill(50.0);
    DetailMap plain = dry_map(std::move(level));
    put_rivers(plain, {river_path({{1, 8}, {10, 8}, {22, 20}})}, 4e6);
    for (const auto& [name, map] :
         {RiverMap{"plain", plain}, RiverMap{"gorge", gorge_map()},
          RiverMap{"valley", valley_map({river_path({{1, 12}, {22, 12}})})}}) {
        CAPTURE(name);
        const lm::DetailGround smooth = over_map(map, -1);  // without octaves
        const lm::DetailGround rough = over_map(map, -5);
        const lm::Channels channels(map.source(), {0, 0},
                                    {map.ground.nx() - 1, map.ground.ny() - 1});
        lm::Xoshiro256ss rng(36);
        int whole = 0;
        int limited = 0;
        for (int k = 0; k < 120000; ++k) {
            const lm::vec2 at = random_place(map, rng);
            const lm::ChannelPull pull = channels.at(at.x, at.y);
            const double beyond = pull.beyond;
            if (!pull.near || beyond == 0.0) {
                continue;
            }
            CAPTURE(at.x, at.y, beyond);
            const double noise_m =
                rough.free_ground(at.x, at.y) - smooth.free_ground(at.x, at.y);
            const double even_m = smooth.channel_ground(at.x, at.y);
            const double ground_m = rough.channel_ground(at.x, at.y);
            if (noise_m > 0.0 && beyond >= lm::channel_noise_reach) {
                REQUIRE_THAT(ground_m, WithinAbs(even_m + noise_m, 1e-9));
                ++whole;
            }
            if (noise_m < 0.0 && beyond <= lm::channel_bank_reach) {
                // f is 0.0672 at a third of the reach.
                REQUIRE(ground_m >= std::min(even_m, pull.bed_m) + 0.068 * noise_m - 1e-9);
                ++limited;
            }
        }
        CHECK(whole > 300);
        CHECK(limited > 300);
    }
}

TEST_CASE("the ground has no step beside a river", "[detail][channels]") {
    constexpr double apart = 1e-7;
    for (const auto& [name, map] : channel_and_floor_maps()) {
        CAPTURE(name, map.world.floor_width_m.empty());
        const lm::DetailGround surface = over_map(map, -4);
        const std::vector<lm::ChannelPart> parts = parts_of(map);
        lm::Xoshiro256ss rng(32);
        int checks = 0;
        const auto check = [&](lm::vec2 at) {
            const double turn = 6.283185307179586 * rng.uniform01();
            const lm::vec2 to = at + apart * lm::vec2{std::cos(turn), std::sin(turn)};
            const lm::vec2 last{map.ground.nx() - 1.0, map.ground.ny() - 1.0};
            if (std::min({at.x, at.y, to.x, to.y}) < 0.0 || std::max(at.x, to.x) > last.x ||
                std::max(at.y, to.y) > last.y) {
                return;
            }
            const double step_m = std::abs(surface.channel_ground(at.x, at.y) -
                                           surface.channel_ground(to.x, to.y));
            ++checks;
            // Asked for only where it fails: writing the places out at each of two million
            // checks takes longer than the ground does.
            if (!(step_m < 1e-3)) {
                CAPTURE(at.x, at.y, to.x, to.y);
                REQUIRE(step_m < 1e-3);
            }
        };
        for (int k = 0; k < 4000; ++k) {
            const std::size_t n = std::min(
                static_cast<std::size_t>(rng.uniform01() * static_cast<double>(parts.size())),
                parts.size() - 1);
            const lm::ChannelPart& part = parts[n];
            const lm::vec2 line = part.end - part.start;
            const lm::vec2 normal =
                (rng.uniform01() < 0.5 ? -1.0 : 1.0) * lm::normalize(lm::vec2{-line.y, line.x});
            // Near a part's end, where a piece ends and rivers join too; on the line; at the
            // edge, the banks' reach and the whole reach; and anywhere about it.
            check(part.end);
            check(along(part, rng.uniform01()));
            for (const double beyond :
                 {0.0, lm::channel_bank_reach, lm::channel_noise_reach, lm::channel_reach,
                  lm::channel_reach * rng.uniform01()}) {
                check(along(part, rng.uniform01()) + (part.half_width + beyond) * normal);
                check(part.end + (part.half_width + beyond) * normal);
            }
            // At the floor's edges, where its gravel ends and the noise is whole, and at the
            // end of its walls.
            const lm::vec2 left = lm::normalize(lm::vec2{-line.y, line.x});
            for (const auto& [half_floor, side] :
                 {std::pair{part.end_left, 1.0}, std::pair{part.end_right, -1.0}}) {
                for (const double beyond : {0.0, lm::gravel_edge, lm::channel_noise_reach,
                                            lm::floor_wall(half_floor, part.half_width)}) {
                    check(part.end + (side * (half_floor + beyond)) * left);
                }
            }
        }
        CHECK(checks > 40000);  // of 80000, less those that lie outside the map
    }
}

TEST_CASE("channels leave the water beside them where it is", "[detail][channels]") {
    for (const auto& [name, map] :
         {RiverMap{"steep coast", steep_coast_map()}, RiverMap{"outlet", outlet_map()}}) {
        CAPTURE(name);
        const lm::DetailGround with = over_map(map, -4);
        const lm::DetailGround without = over_map(without_channels(map), -4);
        const std::vector<lm::ChannelPart> parts = parts_of(map);
        int near = 0;
        for (int y = 0; y <= 16 * 23; ++y) {
            for (int x = 0; x <= 16 * 23; ++x) {
                const double u = x / 16.0;
                const double v = y / 16.0;
                // From channel_water_fade on, the ground is at most as it was.
                if (with.moved_side(u, v) < lm::channel_water_fade) {
                    continue;
                }
                const double free_m = without.channel_ground(u, v);
                const double beyond = beyond_channels(parts, {u, v});
                near += beyond < lm::channel_reach ? 1 : 0;
                if (beyond >= lm::channel_bank_reach) {
                    CAPTURE(u, v);
                    REQUIRE(with.channel_ground(u, v) <= free_m + 1e-9);
                }
            }
        }
        CHECK(near > 0);
    }
}

TEST_CASE("channels are the same on every level and from every box", "[detail][channels]") {
    for (const auto& [name, map] : channel_and_floor_maps()) {
        CAPTURE(name, map.world.floor_width_m.empty());
        const lm::DetailSource source = map.source();
        const lm::DetailGround coarse = over_map(map, -2);
        const lm::DetailGround fine = over_map(map, -5);
        lm::Xoshiro256ss rng(33);
        int near = 0;
        const std::vector<lm::ChannelPart> parts = parts_of(map);
        for (int k = 0; k < 1500; ++k) {
            // On vertices of level -2, the finer level's octaves are 0.
            const lm::vec2 place = random_place(map, rng);
            const lm::vec2 vertex{std::floor(4.0 * place.x) / 4.0, std::floor(4.0 * place.y) / 4.0};
            REQUIRE(same_point(coarse.at(vertex.x, vertex.y), fine.at(vertex.x, vertex.y)));
            REQUIRE(same_point(lm::detail_point(source, -5, place.x, place.y),
                               fine.at(place.x, place.y)));
            near += beyond_channels(parts, place) < lm::channel_reach ? 1 : 0;
        }
        CHECK(near > 20);
    }
}

TEST_CASE("tiles with channels are the same on any number of threads", "[detail][channels]") {
    for (const auto& [name, map] : channel_maps()) {
        CAPTURE(name);
        const lm::DetailSource source = map.source();
        std::vector<lm::PatchId> patches;
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                patches.push_back({-3, x, y});
            }
        }
        lm::set_thread_count(8);
        const std::vector<lm::Tile> tiles = lm::make_tiles(source, patches);
        lm::set_thread_count(0);
        for (std::size_t k = 0; k < tiles.size(); ++k) {
            REQUIRE(same_tile(tiles[k], lm::make_tile(source, patches[k])));
        }
    }
}

TEST_CASE("out of the channels' reach the ground is the free ground", "[detail][channels]") {
    for (const auto& [name, map] : channel_and_floor_maps()) {
        CAPTURE(name, map.world.floor_width_m.empty());
        const lm::DetailGround surface = over_map(map, -4);
        const std::vector<lm::ChannelPart> parts = parts_of(map);
        lm::Xoshiro256ss rng(35);
        int out_of_reach = 0;
        for (int k = 0; k < 2000; ++k) {
            const lm::vec2 at = random_place(map, rng);
            if (std::ranges::none_of(parts, [at](const lm::ChannelPart& part) {
                    return lm::beyond_edge(part, at) < part.reach() - part.half_width;
                })) {
                ++out_of_reach;
                REQUIRE(surface.channel_ground(at.x, at.y) == surface.free_ground(at.x, at.y));
            }
        }
        CHECK(out_of_reach > 500);
    }
}

TEST_CASE("a river wider than a cell has its bed as wide as it is drawn", "[detail][channels]") {
    const DetailMap map = wide_river_map();
    const lm::DetailGround surface = over_map(map, -2);
    for (const lm::ChannelPart& part : parts_of(map)) {
        REQUIRE(part.half_width == lm::river_max_half_width_cells);
        if (part.start.x < 5.0 || part.end.x > 18.0) {
            continue;
        }
        for (const double side : {-1.0, 1.0}) {
            const auto ground = [&](double away) {
                return surface.channel_ground(part.start.x, 12.0 + side * away);
            };
            const double edge = part.half_width;
            // Within the river its bed, and level with the river at the edge. The parts
            // downstream are lower by up to the fall over the river's half-width.
            const double fall_m = 2.0 * edge;
            CHECK(ground(edge - 0.01) < part.start_bed_m);
            CHECK(ground(edge - 0.01) >= part.start_bed_m - fall_m - 0.1 * part.depth_m);
            CHECK(ground(0.0) < part.start_bed_m - part.depth_m);
            // Beyond it the bank, which lets the ground rise by its slope and no faster.
            const double beyond = 0.05;
            const double bank_m = lm::channel_bank_slope * 4.0 * beyond /
                                  (1.0 - beyond / lm::channel_bank_reach);
            CHECK(ground(edge + beyond) <= part.start_bed_m + bank_m + 1e-9);
            CHECK(ground(edge + beyond) > ground(edge - 0.01));
        }
    }
}

TEST_CASE("a source with rivers of another grid is refused", "[detail][channels]") {
    DetailMap map = valley_map({river_path({{1, 12}, {22, 12}})});
    map.rivers->drainage.area_m2 = lm::Field2D<double>(23, 24, 100.0);
    CHECK_THROWS_AS(map.source(), std::invalid_argument);
}
