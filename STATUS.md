# Status

Read this first after a break. Claude updates it at the end of every step.

## Current step

None in progress. Next: S3.

## Done

- Step 0: build tools and SDL3 dependencies installed (CMake 4.2.3, Ninja 1.11.1, GCC 13.3).
- S1: repository and build skeleton. Presets `debug` (ASan + UBSan) and `release` (`-O2`), option targets `lm_warnings` / `lm_sanitize` / `lm_options`, `lm_core` with a per-build git version header, `lmcli --version`. Include root is `src/` (`#include "core/version.hpp"`). `.claude/` is gitignored.
- S2: Catch2 v3.16.1 (pinned tarball + SHA-256) with `ctest --preset debug|release`; `Field2D<T>` (row-major, i east/fastest, j north, origin = outer corner of cell (0,0), signed int indices, `Field2D<bool>` blocked); `SplitMix64`, `splitmix64_mix`, `Xoshiro256ss` with `uniform01` (top 53 bits) and state save/restore; FNV-1a 64 and `hash_field` (hashes nx, ny, then raw LE values; excludes dx and origin). Known-answer values come from Vigna's reference C code. 20 tests.

## Next action

S3: vendor stb_image_write (`lm::write_png8`), own `write_pgm16` (P5, big-endian) with a `.toml` sidecar, `lmcli test-image out/`, Python venv with numpy and matplotlib, `lmio.py` and `check_pgm.py`. Then tag `m0`.

## Open questions

None.
