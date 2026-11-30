# Third-party code

Only the libraries allowed by decision D13 in `PLAN.md`. Each one is pinned to an exact release.

| Library | Version | Licence | How it is included | Used by |
|---|---|---|---|---|
| Catch2 | v3.16.1 (released 2026-10-08) | BSL-1.0 | CMake FetchContent, release tarball with SHA-256 checksum (`CMakeLists.txt`) | `tests/` only |
| stb_image_write | v1.19, `nothings/stb` commit `6b5799bae8a1fe3792691ef4b72ae26434c3e799` (2026-11-19) | MIT or public domain (Unlicense), your choice | Vendored unmodified in `third_party/stb/stb_image_write.h`, SHA-256 `5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b`. Compiled once in `third_party/stb/stb_image_write.cpp` with `STBI_WRITE_NO_STDIO`, without our warning flags. | `lm_io` (`write_png8`) |

To update stb: download `https://raw.githubusercontent.com/nothings/stb/<commit>/stb_image_write.h`, then update the commit, version and SHA-256 above.

## Analysis tools (Python, not linked)

numpy 2.5.5 and matplotlib 3.11.2 (both BSD-style licences), with dependencies pinned in `tools/python/requirements.txt`. Installed into `tools/.venv/` (gitignored), used only by scripts in `tools/python/`.

## Reference code (not linked)

- **SplitMix64 and xoshiro256\*\*:** Sebastiano Vigna's public-domain reference C code at prng.di.unimi.it (`splitmix.c`, `xoshiro256starstar.c`). It's used only to produce the known-answer values in `tests/test_rng.cpp`. `src/core/rng.hpp` is a self-written C++ version.
