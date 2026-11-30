# Third-party code

Only the libraries allowed by decision D13 in `PLAN.md`. Each one is pinned to an exact release.

| Library | Version | Licence | How it is included | Used by |
|---|---|---|---|---|
| Catch2 | v3.16.1 (released 2026-10-08) | BSL-1.0 | CMake FetchContent, release tarball with SHA-256 checksum (`CMakeLists.txt`) | `tests/` only |

## Reference code (not linked)

- **SplitMix64 and xoshiro256\*\*:** Sebastiano Vigna's public-domain reference C code at prng.di.unimi.it (`splitmix.c`, `xoshiro256starstar.c`). It's used only to produce the known-answer values in `tests/test_rng.cpp`. `src/core/rng.hpp` is a self-written C++ version.
