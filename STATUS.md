# Status

Read this first after a break. Claude updates it at the end of every step.

## Current step

None in progress. Next: S2.

## Done

- Step 0: build tools and SDL3 dependencies installed (CMake 4.2.3, Ninja 1.11.1, GCC 13.3).
- S1: repository and build skeleton. Presets `debug` (ASan + UBSan) and `release` (`-O2`), option targets `lm_warnings` / `lm_sanitize` / `lm_options`, `lm_core` with a per-build git version header, `lmcli --version`. Include root is `src/` (`#include "core/version.hpp"`). `.claude/` is gitignored.

## Next action

S2: Catch2 v3, `Field2D<T>`, SplitMix64 and xoshiro256** RNG, FNV-1a hash.

## Open questions

None.
