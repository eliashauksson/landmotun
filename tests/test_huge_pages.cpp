// The replaced operator new (core/huge_pages.cpp), where this build links it.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <new>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#ifdef LM_HUGE_PAGES
namespace {

// Whether the system was asked for huge pages for the memory at this address: the flag
// "hg" of its mapping in /proc/self/smaps. It says nothing of whether they were given.
bool asked_for_huge_pages(const void* address) {
    const auto at = reinterpret_cast<std::uintptr_t>(address);
    std::ifstream maps("/proc/self/smaps");
    bool inside = false;
    for (std::string line; std::getline(maps, line);) {
        unsigned long begin = 0;
        unsigned long end = 0;
        if (std::sscanf(line.c_str(), "%lx-%lx ", &begin, &end) == 2) {
            inside = at >= begin && at < end;
        } else if (inside && line.starts_with("VmFlags:")) {
            return (line + " ").find(" hg ") != std::string::npos;
        }
    }
    return false;
}

}  // namespace
#endif

TEST_CASE("huge pages: asked for inside a large block", "[core]") {
#ifdef LM_HUGE_PAGES
    if (!std::filesystem::exists("/sys/kernel/mm/transparent_hugepage/enabled")) {
        SKIP("this system has no transparent huge pages");
    }
    constexpr std::size_t mib = std::size_t{1} << 20;
    const auto middle = [](const std::vector<double>& block) {
        return block.data() + block.size() / 2;
    };
    {
        std::vector<double> large(64 * mib / sizeof(double), 1.0);
        CHECK(asked_for_huge_pages(middle(large)));
        // The smallest, at a size that is no whole number of pages, beside the first.
        std::vector<double> least(4 * mib / sizeof(double) + 1, 2.0);
        CHECK(asked_for_huge_pages(middle(least)));
        CHECK(large.front() + large.back() + least.front() + least.back() == 6.0);
    }
    std::vector<double> small(mib / sizeof(double), 1.0);
    CHECK(small.back() == 1.0);
    CHECK_THROWS_AS(::operator new(std::numeric_limits<std::size_t>::max()), std::bad_alloc);
    CHECK_THROWS_AS(::operator new(std::numeric_limits<std::size_t>::max() / 4), std::bad_alloc);
#else
    SKIP("this build keeps the system's operator new");
#endif
}
