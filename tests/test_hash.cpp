#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"
#include "core/hash.hpp"

using lm::crc32;
using lm::Field2D;
using lm::fnv1a64;
using lm::hash_field;

TEST_CASE("FNV-1a 64 matches the published test vectors", "[hash]") {
    // From the FNV reference test vectors (Fowler/Noll/Vo).
    CHECK(fnv1a64("") == 0xcbf29ce484222325ULL);
    CHECK(fnv1a64("a") == 0xaf63dc4c8601ec8cULL);
    CHECK(fnv1a64("foobar") == 0x85944171f73967e8ULL);
}

TEST_CASE("FNV-1a 64 chaining equals hashing the concatenation", "[hash]") {
    CHECK(fnv1a64("bar", fnv1a64("foo")) == fnv1a64("foobar"));
}

TEST_CASE("CRC-32 matches published check values", "[hash][crc32]") {
    const auto crc_of = [](std::string_view text) {
        return crc32(std::as_bytes(std::span(text.data(), text.size())));
    };
    CHECK(crc_of("") == 0u);
    CHECK(crc_of("123456789") == 0xCBF43926u);  // the standard CRC-32 check value
    CHECK(crc_of("The quick brown fox jumps over the lazy dog") == 0x414FA339u);
}

TEST_CASE("CRC-32 chaining equals checksumming the concatenation", "[hash][crc32]") {
    const std::string_view text = "123456789";
    const auto bytes = std::as_bytes(std::span(text.data(), text.size()));
    CHECK(crc32(bytes.subspan(4), crc32(bytes.first(4))) == crc32(bytes));
}

namespace {

// 3 x 2 field with values in memory order:
//   j=0: 0.0, 1.0, -2.5
//   j=1: 1e300, -0.0, 0.125
Field2D<double> sample_field() {
    Field2D<double> f(3, 2, 10.0);
    f(0, 0) = 0.0;
    f(1, 0) = 1.0;
    f(2, 0) = -2.5;
    f(0, 1) = 1e300;
    f(1, 1) = -0.0;
    f(2, 1) = 0.125;
    return f;
}

}  // namespace

TEST_CASE("hash_field matches an independent Python computation", "[hash]") {
    // Python: FNV-1a over struct.pack("<QQ", 3, 2) + struct.pack("<6d", *values)
    CHECK(hash_field(sample_field()) == 0xc5fecd68c011106aULL);
}

TEST_CASE("hash_field is sensitive to values, sign of zero and shape", "[hash]") {
    const std::uint64_t base = hash_field(sample_field());

    auto changed = sample_field();
    changed(2, 1) = 0.25;
    CHECK(hash_field(changed) != base);

    // -0.0 == 0.0 numerically, but golden tests are bit-exact.
    auto zero_sign = sample_field();
    zero_sign(1, 1) = 0.0;
    CHECK(hash_field(zero_sign) != base);

    const auto sample = sample_field();

    // Same values in memory, different shape.
    Field2D<double> transposed(2, 3, 10.0);
    std::ranges::copy(sample.values(), transposed.values().begin());
    CHECK(hash_field(transposed) != base);

    // dx is not part of the hash.
    Field2D<double> other_dx(3, 2, 99.0);
    std::ranges::copy(sample.values(), other_dx.values().begin());
    CHECK(hash_field(other_dx) == base);
}
