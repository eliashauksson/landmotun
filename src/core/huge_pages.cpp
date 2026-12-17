// HUGE PAGES. Replaces the program's operator new, so that large arrays lie on huge
// pages. A block of huge_block_bytes or more starts on a huge_page_bytes boundary, is
// a whole number of them long, and asks the system for huge pages. It is then mapped
// in by 2 MiB and not by 4 KiB, with far fewer page faults when it is first written,
// which for a step's working arrays is in every step.
//
// Only a request: where the system grants none (transparent_hugepage is "never", or
// memory is in too small pieces), the block works as any other. Nothing but time
// depends on it.
//
// The array and nothrow forms of new and delete are not replaced: the standard
// library's call these. Its aligned forms use aligned_alloc and free themselves, as
// the large blocks here do.
//
// Linked into our programs and not part of lm_core, because a replacement in a static
// library is linked only by chance (CMakeLists.txt here). Linux only, and not in
// builds with a sanitizer, which has an operator new of its own.

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <new>

#include <sys/mman.h>

namespace {

constexpr std::size_t huge_page_bytes = std::size_t{2} << 20;
constexpr std::size_t huge_block_bytes = std::size_t{4} << 20;

void* allocate(std::size_t size) {
    if (size < huge_block_bytes) {
        return std::malloc(size > 0 ? size : 1);
    }
    if (size > std::numeric_limits<std::size_t>::max() - huge_page_bytes) {
        return nullptr;  // rounding up would overflow
    }
    const std::size_t rounded = (size + huge_page_bytes - 1) / huge_page_bytes * huge_page_bytes;
    void* const block = std::aligned_alloc(huge_page_bytes, rounded);
    if (block != nullptr) {
        madvise(block, rounded, MADV_HUGEPAGE);  // a failure leaves small pages
    }
    return block;
}

}  // namespace

void* operator new(std::size_t size) {
    void* const block = allocate(size);
    if (block == nullptr) {
        throw std::bad_alloc();
    }
    return block;
}

void operator delete(void* block) noexcept { std::free(block); }

void operator delete(void* block, std::size_t) noexcept { std::free(block); }
