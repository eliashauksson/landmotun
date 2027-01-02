// HUGE PAGES. Replaces the program's operator new, so that large arrays lie on huge
// pages. For a block of huge_block_bytes or more, the system is asked for huge pages
// for every whole page of huge_page_bytes inside it. The block is then mapped in by
// 2 MiB and not by 4 KiB, with far fewer page faults when it is first written, which
// for a step's working arrays is in every step.
//
// The block itself stays where malloc puts it. Do not align it to huge_page_bytes:
// with that, "uplift", a loop over five arrays at once, took 5 times as long at 4096^2
// (measured; the cause is not established, but arrays that all start at the same place
// of a huge page compete for the same sets of the cache).
//
// Only a request: where the system grants none (transparent_hugepage is "never", or
// memory is in too small pieces), the block works as any other. Nothing but time
// depends on it.
//
// A large block that is freed may be kept for the next request (KEPT BLOCKS,
// core/kept_blocks.hpp).
//
// The array and nothrow forms of new and delete are not replaced: the standard
// library's call these. Its aligned forms use aligned_alloc and free themselves.
//
// Linked into our programs and not part of lm_core, because a replacement in a static
// library is linked only by chance (CMakeLists.txt here). Linux only, and not in
// builds with a sanitizer, which has an operator new of its own.

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>

#include <malloc.h>
#include <sys/mman.h>

#include "core/kept_blocks.hpp"

namespace {

constexpr std::size_t huge_page_bytes = std::size_t{2} << 20;
// So large that a whole huge page always lies inside.
constexpr std::size_t huge_block_bytes = 2 * huge_page_bytes;
// Large blocks are asked of malloc in whole multiples of this. malloc gives up to a page more,
// which isn't ours to use, so this many bytes tell from a block's size what was asked for.
constexpr std::size_t block_grain = std::size_t{64} << 10;

void ask_for_huge_pages(void* block, std::size_t size) {
    std::align(huge_page_bytes, huge_page_bytes, block, size);  // moves both to the first one
    madvise(block, size / huge_page_bytes * huge_page_bytes, MADV_HUGEPAGE);  // may fail
}

}  // namespace

void* operator new(std::size_t size) {
    const bool large = size >= huge_block_bytes;
    if (large && lm::detail::keepers > 0) {
        if (void* const kept = lm::detail::take_kept_block(size)) {
            return kept;
        }
    }
    const std::size_t asked = large ? (size + block_grain - 1) / block_grain * block_grain
                                    : std::max<std::size_t>(size, 1);
    void* block = asked >= size ? std::malloc(asked) : nullptr;  // else the sum ran over
    if (block == nullptr && asked >= size && lm::detail::free_kept_blocks()) {
        block = std::malloc(asked);
    }
    if (block == nullptr) {
        throw std::bad_alloc();
    }
    if (large) {
        ask_for_huge_pages(block, size);
    }
    return block;
}

void operator delete(void* block) noexcept {
    if (block != nullptr && lm::detail::keepers > 0) {
        const std::size_t size = malloc_usable_size(block) / block_grain * block_grain;
        if (size >= huge_block_bytes && lm::detail::keep_block(block, size)) {
            return;
        }
    }
    std::free(block);
}

void operator delete(void* block, std::size_t) noexcept { operator delete(block); }
