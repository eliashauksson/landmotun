#pragma once

// FNV-1a 64-bit hash, used for golden tests ("this field must hash to X").
// Not cryptographic. Hashes are only compared for bit-exact equality.

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "core/field2d.hpp"

namespace lm {

inline constexpr std::uint64_t fnv1a64_offset_basis = 0xcbf29ce484222325ULL;
inline constexpr std::uint64_t fnv1a64_prime = 0x100000001b3ULL;

// Hashes bytes, continuing from h. Chaining is the same as hashing the
// concatenation: fnv1a64(b, fnv1a64(a)) == fnv1a64(a + b).
std::uint64_t fnv1a64(std::span<const std::byte> bytes,
                      std::uint64_t h = fnv1a64_offset_basis);

std::uint64_t fnv1a64(std::string_view text, std::uint64_t h = fnv1a64_offset_basis);

// Hash of a field's shape and values:
//   FNV-1a over [nx as u64 LE][ny as u64 LE][values as raw LE bytes, row-major]
// Bit-exact: 0.0 and -0.0 hash differently, as do different NaN payloads.
// dx and origin are not included.
template <typename T>
std::uint64_t hash_field(const Field2D<T>& field) {
    static_assert(std::is_trivially_copyable_v<T>, "hash_field needs raw-byte values");
    // The definition is little-endian bytes; on a big-endian machine this
    // would need byte swapping. All supported targets are little-endian.
    static_assert(std::endian::native == std::endian::little, "big-endian not supported");

    const std::uint64_t shape[2] = {static_cast<std::uint64_t>(field.nx()),
                                    static_cast<std::uint64_t>(field.ny())};
    std::uint64_t h = fnv1a64(std::as_bytes(std::span(shape)));
    return fnv1a64(std::as_bytes(field.values()), h);
}

}  // namespace lm
