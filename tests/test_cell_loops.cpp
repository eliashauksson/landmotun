// The loops over cells on all threads (sim/cell_loops.hpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "sim/cell_loops.hpp"

namespace {

// None, one, a block and one more, and so many that the blocks get longer.
constexpr std::size_t counts[] = {0, 1, lm::cells_per_task, lm::cells_per_task + 1, 3 * lm::cells_per_task,
                                  lm::detail::most_blocks * lm::cells_per_task + 1};

struct Threads {
    explicit Threads(unsigned count) { lm::set_thread_count(count); }
    ~Threads() { lm::set_thread_count(0); }
    Threads(const Threads&) = delete;
    Threads& operator=(const Threads&) = delete;
};

}  // namespace

TEST_CASE("sums in blocks are as good as exact, whatever the threads", "[sim][parallel]") {
    for (const std::size_t count : counts) {
        CAPTURE(count);
        // Whole numbers, so that integers give the exact sums. In the first one 2^60 and its
        // opposite, blocks apart, hide from a plain sum what lies between, and from sums of
        // blocks that lose their corrections too.
        constexpr std::int64_t huge = std::int64_t{1} << 60;
        const auto value = [count](std::size_t k) {
            const auto small = static_cast<std::int64_t>(k % 1000) - 300;
            return count < 1000 ? small : k == 2 ? huge : k == count - 2 ? -huge : small;
        };
        std::int64_t first = 0;
        std::int64_t second = 0;
        for (std::size_t k = 0; k < count; ++k) {
            first += value(k);
            second += static_cast<std::int64_t>(k);
        }
        for (const unsigned threads : {1u, 2u, 8u}) {
            const Threads set(threads);
            const auto [a, b] = lm::detail::sum_cells<2>(count, [&](std::size_t k, auto& sum) {
                sum[0].add(static_cast<double>(value(k)));
                sum[1].add(static_cast<double>(k));
            });
            CHECK(a == static_cast<double>(first));
            CHECK(b == static_cast<double>(second));
        }
    }
}

TEST_CASE("sums in blocks have the same bits for any number of threads", "[sim][parallel]") {
    std::vector<double> values(3 * lm::cells_per_task + 77);
    lm::Xoshiro256ss rng(3);
    for (double& v : values) {
        v = std::pow(10.0, 30.0 * rng.uniform01() - 15.0) * (rng.next() % 2 == 0 ? 1.0 : -1.0);
    }
    const auto sum = [&] {
        return lm::detail::sum_cells<1>(
            values.size(), [&](std::size_t k, auto& s) { s[0].add(values[k]); })[0];
    };
    const double expected = [&] {
        const Threads one(1);
        return sum();
    }();
    for (const unsigned threads : {2u, 3u, 8u}) {
        const Threads set(threads);
        CHECK(sum() == expected);
    }
}

TEST_CASE("the largest value is found in any block", "[sim][parallel]") {
    for (const std::size_t count : counts) {
        CAPTURE(count);
        CHECK(lm::detail::largest_of(count, [](std::size_t) { return -3.0; }) == 0.0);
        for (const std::size_t place : {std::size_t{0}, count / 2, count - 1}) {
            if (place < count) {
                CHECK(lm::detail::largest_of(count, [&](std::size_t k) {
                          return k == place ? 7.25 : 7.0;
                      }) == 7.25);
            }
        }
    }
}

TEST_CASE("the cells found are those of one walk, without new memory", "[sim][parallel]") {
    for (const std::size_t count : counts) {
        CAPTURE(count);
        // In runs, so that some blocks have none and some have every cell.
        const auto test = [](std::size_t k) { return k % 70'000 < 30'000 && k % 7 != 3; };
        std::vector<std::uint32_t> expected;
        for (std::size_t k = 0; k < count; ++k) {
            if (test(k)) {
                expected.push_back(static_cast<std::uint32_t>(k));
            }
        }
        std::vector<std::uint32_t> found{5, 6, 7};  // what was there before goes
        lm::detail::find_cells(count, found, test);
        CHECK(found == expected);

        std::vector<std::uint32_t> with_room;
        with_room.reserve(count);
        const auto* place = with_room.data();
        lm::detail::find_cells(count, with_room, test);
        CHECK(with_room == expected);
        CHECK(with_room.data() == place);
    }
}
