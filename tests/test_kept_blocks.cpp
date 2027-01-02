// KEPT BLOCKS (core/kept_blocks.hpp), where this build links the operator new that uses them.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <optional>
#include <vector>

#ifdef __linux__
#include <unistd.h>
#endif

#include <catch2/catch_test_macros.hpp>

#include "core/kept_blocks.hpp"
#include "io/config.hpp"
#include "session/sim_thread.hpp"
#include "sim/commands.hpp"
#include "sim/evolution.hpp"
#include "sim/world.hpp"

namespace {

constexpr std::size_t mib = std::size_t{1} << 20;

// Asks for a block, frees it, and returns where it was.
std::uintptr_t freed_block(std::size_t size) {
    void* const block = ::operator new(size);
    const auto at = reinterpret_cast<std::uintptr_t>(block);
    ::operator delete(block);
    return at;
}

[[maybe_unused]] std::uintptr_t place_of(const void* block) {
    return reinterpret_cast<std::uintptr_t>(block);
}

}  // namespace

TEST_CASE("a large block is kept for the next request that it fits", "[core]") {
#ifdef LM_HUGE_PAGES
    // Far above every size that the system's allocator itself holds back (32 MiB).
    constexpr std::size_t size = 64 * mib;
    std::optional<lm::KeepBlocks> keep(std::in_place, 1024 * mib);
    const std::uintptr_t first = freed_block(size);
    REQUIRE(lm::KeepBlocks::kept_bytes() >= size);

    // Too large a request, one that would waste over an eighth, and a small one.
    std::vector<void*> others;
    for (const std::size_t other : {size + 8 * mib, size / 9 * 7, std::size_t{100}}) {
        others.push_back(::operator new(other));
        CHECK(place_of(others.back()) != first);
    }
    CHECK(lm::KeepBlocks::kept_bytes() >= size);
    void* const again = ::operator new(size - size / 16);
    CHECK(place_of(again) == first);
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
    ::operator delete(again);
    for (void* const other : others) {
        ::operator delete(other);
    }

    // Of two that fit, the smaller.
    lm::detail::free_kept_blocks();
    void* const larger = ::operator new(size + 2 * mib);
    void* const smaller = ::operator new(size + mib);
    const std::uintptr_t place = place_of(smaller);
    ::operator delete(larger);
    ::operator delete(smaller);
    void* const fitting = ::operator new(size);
    CHECK(place_of(fitting) == place);
    ::operator delete(fitting);
    keep.reset();
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("a kept block counts with what was asked of the system for it", "[core]") {
#ifdef LM_HUGE_PAGES
    const lm::KeepBlocks keep(1024 * mib);
    freed_block(64 * mib - 100);  // in multiples of 64 KiB
    // The system gives up to a page more, which no later owner may use.
    CHECK(lm::KeepBlocks::kept_bytes() == 64 * mib);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("the memory of kept blocks goes back to the system", "[core]") {
#ifdef LM_HUGE_PAGES
    const auto resident = [] {
        std::ifstream file("/proc/self/statm");
        std::size_t all = 0;
        std::size_t pages = 0;
        file >> all >> pages;
        return pages * static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    };
    std::optional<lm::KeepBlocks> keep(std::in_place, 1024 * mib);
    const std::size_t before = resident();
    // And small ones, which the allocator itself holds on to, as one after them is in use.
    std::vector<std::vector<char>> small(2000);
    for (std::vector<char>& some : small) {
        some.assign(50'000, 'x');
    }
    const std::vector<char> in_use(50'000, 'x');
    void* const block = ::operator new(256 * mib);
    std::memset(block, 1, 256 * mib);
    ::operator delete(block);
    small.clear();
    REQUIRE(resident() >= before + 340 * mib);  // of 351
    keep.reset();
    CHECK(resident() <= before + 10 * mib);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("a kept block goes after a step that doesn't ask for it", "[core]") {
#ifdef LM_HUGE_PAGES
    constexpr std::size_t size = 64 * mib;
    const lm::KeepBlocks keep(1024 * mib);
    lm::KeepBlocks::next_step();
    freed_block(size);
    lm::KeepBlocks::next_step();
    CHECK(lm::KeepBlocks::kept_bytes() >= size);
    freed_block(size);  // asked for, so its step begins again
    lm::KeepBlocks::next_step();
    CHECK(lm::KeepBlocks::kept_bytes() >= size);
    lm::KeepBlocks::next_step();
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("a run lets go of what its steps don't ask for", "[core]") {
#ifdef LM_HUGE_PAGES
    const lm::KeepBlocks keep(1024 * mib);  // outlives the run
    freed_block(64 * mib);
    REQUIRE(lm::KeepBlocks::kept_bytes() >= 64 * mib);
    const lm::Config config = lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml");
    lm::World world = lm::generate_world(config);  // its own arrays are too small to be kept
    lm::CommandQueue commands;
    const lm::RunSettings settings = lm::run_settings(config);
    lm::run(world, commands, settings.boundary, settings.processes, settings.dt_s, 3);
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("no more is kept than the keeper allows", "[core]") {
#ifdef LM_HUGE_PAGES
    std::optional<lm::KeepBlocks> larger(std::in_place, 200 * mib);
    const lm::KeepBlocks smaller(100 * mib);  // the larger limit holds
    std::vector<void*> held;
    for (const std::size_t size : {80 * mib, 110 * mib, 40 * mib}) {
        held.push_back(::operator new(size));
    }
    ::operator delete(held[0]);
    ::operator delete(held[1]);
    const std::size_t two = lm::KeepBlocks::kept_bytes();
    CHECK((two >= 190 * mib && two <= 200 * mib));
    ::operator delete(held[2]);  // would be 230
    CHECK(lm::KeepBlocks::kept_bytes() == two);
    // What is taken again makes room.
    held[0] = ::operator new(80 * mib);
    CHECK(lm::KeepBlocks::kept_bytes() < two - 79 * mib);
    freed_block(40 * mib);
    CHECK(lm::KeepBlocks::kept_bytes() >= 150 * mib);
    ::operator delete(held[0]);
#else
    SKIP("this build keeps the system's operator new");
#endif
}

TEST_CASE("a run keeps nothing on a small map", "[core]") {
    CHECK(lm::most_kept_bytes(1024 * 1024) == 0);
    CHECK(lm::most_kept_bytes(2048 * 2048) == 256 * mib);
    const lm::KeepBlocks keep(lm::most_kept_bytes(1024 * 768));
    freed_block(64 * mib);
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
}

TEST_CASE("blocks are kept only while somebody asks for it", "[core]") {
    freed_block(64 * mib);
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
    std::optional<lm::KeepBlocks> outer(std::in_place, 1024 * mib);
    {
        const lm::KeepBlocks inner(1024 * mib);
        freed_block(64 * mib);
    }
#ifdef LM_HUGE_PAGES
    CHECK(lm::KeepBlocks::kept_bytes() >= 64 * mib);  // the outer one still lives
#endif
    outer.reset();
    CHECK(lm::KeepBlocks::kept_bytes() == 0);
}
