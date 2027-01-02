#pragma once

// KEPT BLOCKS (speed step 3e). A step asks for the same large arrays as the step before it and
// frees them at its end. The system then takes the memory back, and has to clear all of it
// again for the next step. So while a KeepBlocks lives, a large block that is freed is kept
// and given to the next request that it fits.
//
// It works through the programs' operator new and delete (core/huge_pages.cpp), so for every
// large array and on every thread. Where a build doesn't link them, nothing is ever kept.
// Nothing but time and memory depends on it: a block comes back with what its last owner left
// in it, as any block of operator new may.
//
// What is kept is bounded twice. next_step frees every block that the step before did not ask
// for. And a block that would bring the whole above the keeper's limit is freed as ever. For a
// run the limit is most_kept_bytes: at 4096 x 4096 a step then needs 10 % more memory at
// its peak, without a limit 19 % for a step that is 3 to 4 % shorter (lmcli, speed step 3e).

#include <atomic>
#include <cstddef>

namespace lm {

// The limit for a run on a map of so many cells: eight arrays of doubles on its grid. None at
// 1024 x 1024 and below, whose arrays the system's allocator mostly holds back by itself: there
// keeping them saved no time that could be measured, for 9 % more memory.
constexpr std::size_t most_kept_bytes(std::size_t cells) {
    return cells > std::size_t{1024} * 1024 ? 64 * cells : 0;
}

class KeepBlocks {
public:
    // Of several that live at once the largest limit holds, until the last of them goes.
    explicit KeepBlocks(std::size_t most_bytes);
    // The last one to go frees all that is kept, and asks the allocator to give back what it
    // holds of smaller blocks.
    ~KeepBlocks();
    KeepBlocks(const KeepBlocks&) = delete;
    KeepBlocks& operator=(const KeepBlocks&) = delete;

    // Marks the start of a step. Does nothing if nothing is kept.
    static void next_step();

    // Of all kept blocks, for tests.
    static std::size_t kept_bytes();
};

namespace detail {

// How many KeepBlocks live.
inline constinit std::atomic<int> keepers = 0;

// A kept block of at least size bytes, but not of much more, or null.
void* take_kept_block(std::size_t size) noexcept;
// Keeps a block of malloc with room for size bytes. Returns false if it is the caller's to
// free.
bool keep_block(void* block, std::size_t size) noexcept;
// Frees all that is kept. Returns whether there was any.
bool free_kept_blocks() noexcept;

}  // namespace detail

}  // namespace lm
