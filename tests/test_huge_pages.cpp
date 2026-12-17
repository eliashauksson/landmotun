// The replaced operator new (core/huge_pages.cpp), where this build links it.

#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <vector>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("huge pages: a large block starts on a 2 MiB boundary", "[core]") {
#ifdef LM_HUGE_PAGES
    constexpr std::size_t mib = std::size_t{1} << 20;
    const auto offset = [](const std::vector<double>& block) {
        return reinterpret_cast<std::uintptr_t>(block.data()) % (2 * mib);
    };
    {
        std::vector<double> large(64 * mib / sizeof(double), 1.0);
        CHECK(offset(large) == 0);
        large.back() = 2.0;
        CHECK(large.front() + large.back() == 3.0);
        // A size that is no whole number of pages, while the first block is held.
        std::vector<double> odd(5 * mib / sizeof(double) + 1, 1.0);
        CHECK(offset(odd) == 0);
        CHECK(odd.back() == 1.0);
    }
    std::vector<double> small(mib / sizeof(double), 1.0);
    CHECK(small.back() == 1.0);
    // A size that cannot be rounded up, and one there is no memory for.
    CHECK_THROWS_AS(::operator new(std::numeric_limits<std::size_t>::max()), std::bad_alloc);
    CHECK_THROWS_AS(::operator new(std::numeric_limits<std::size_t>::max() / 4), std::bad_alloc);
#else
    SKIP("this build keeps the system's operator new");
#endif
}
