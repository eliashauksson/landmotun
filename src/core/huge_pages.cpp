// HUGE PAGES. Replaces the program's operator new, so that large arrays lie on huge
// pages. For a block of huge_block_bytes or more, the system is asked for huge pages
// for every whole page of huge_page_bytes inside it. The block is then mapped in by
// 2 MiB and not by 4 KiB, with far fewer page faults when it is first written, which
// for a step's working arrays is in every step.
//
// The block itself stays where malloc puts it. Do not align it to huge_page_bytes:
// arrays that all start at the same place of a huge page fall on the same sets of the
// cache, and a loop over several of them at once gets slower (measured at 4096^2:
// "uplift", with five, took 5 times as long).
//
// Only a request: where the system grants none (transparent_hugepage is "never", or
// memory is in too small pieces), the block works as any other. Nothing but time
// depends on it.
//
// The array and nothrow forms of new and delete are not replaced: the standard
// library's call these. Its aligned forms use aligned_alloc and free themselves.
//
// Linked into our programs and not part of lm_core, because a replacement in a static
// library is linked only by chance (CMakeLists.txt here). Linux only, and not in
// builds with a sanitizer, which has an operator new of its own.

#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>

#include <sys/mman.h>

namespace {

constexpr std::size_t huge_page_bytes = std::size_t{2} << 20;
constexpr std::size_t huge_block_bytes = std::size_t{4} << 20;

void ask_for_huge_pages(void* block, std::size_t size) {
    // The first boundary inside the block; a block of two pages or more has one.
    if (std::align(huge_page_bytes, huge_page_bytes, block, size) != nullptr) {
        // A failure leaves small pages.
        madvise(block, size / huge_page_bytes * huge_page_bytes, MADV_HUGEPAGE);
    }
}

}  // namespace

void* operator new(std::size_t size) {
    void* const block = std::malloc(size > 0 ? size : 1);
    if (block == nullptr) {
        throw std::bad_alloc();
    }
    if (size >= huge_block_bytes) {
        ask_for_huge_pages(block, size);
    }
    return block;
}

void operator delete(void* block) noexcept { std::free(block); }

void operator delete(void* block, std::size_t) noexcept { std::free(block); }
