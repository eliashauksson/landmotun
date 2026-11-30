# Status

Read this first after a break. Claude updates it at the end of every step.

## Current step

None in progress. M0 is complete (tag `m0`); M1 is under way. Next: S5.

## Done

- Step 0: build tools and SDL3 dependencies installed (CMake 4.2.3, Ninja 1.11.1, GCC 13.3).
- S1: repository and build skeleton. Presets `debug` (ASan + UBSan) and `release` (`-O2`), option targets `lm_warnings` / `lm_sanitize` / `lm_options`, `lm_core` with a per-build git version header, `lmcli --version`. Include root is `src/` (`#include "core/version.hpp"`). `.claude/` is gitignored.
- S2: Catch2 v3.16.1 (pinned tarball + SHA-256) with `ctest --preset debug|release`; `Field2D<T>` (row-major, i east/fastest, j north, origin = outer corner of cell (0,0), signed int indices, `Field2D<bool>` blocked); `SplitMix64`, `splitmix64_mix`, `Xoshiro256ss` with `uniform01` (top 53 bits) and state save/restore; FNV-1a 64 and `hash_field` (hashes nx, ny, then raw LE values; excludes dx and origin). Known-answer values come from Vigna's reference C code. 20 tests.
- S3: image output and Python check (closes M0). 29 tests.
  - `lm_io` library (`src/io/`), linking `lm_core` and the vendored stb only.
  - Vendored stb_image_write v1.19 (`third_party/stb/`, target `lm_stb`, built without our warnings, `STBI_WRITE_NO_STDIO`).
  - `lm::write_png8(path, w, h, channels, pixels)`: raw buffer, rows top to bottom, 1–4 interleaved channels.
  - `lm::write_pgm16(path, Field2D<uint16_t>, scale, offset)`: P5, maxval 65535, big-endian, plus a sidecar.
  - `lm::toml_float(double)`: shortest round-trip TOML float; adds `.0` only when there is no `.` or `e`. Reusable for S5/S6 config output.
  - `lmcli test-image <dir>`: writes `gradient.png` and `pattern.pgm` (+ `.toml`).
  - Python venv `tools/.venv/` from `tools/python/requirements.txt` (numpy 2.5.5, matplotlib 3.11.2, dependencies pinned). `lmio.read_pgm16`, `check_pgm.py`.
- S4: gradient noise. 43 tests, passing in debug and release. Noise image checked by eye.
  - `lm_sim` library (`src/sim/`), linking `lm_core` only.
  - `lm::gradient_noise2(x, y, seed)` (lattice units) and `lm::gradient_noise2_m(x_m, y_m, wavelength_m, seed)`.
  - `lmcli noise-image <dir> [--seed N]`.

## Conventions (later steps depend on these)

- **The noise definition is frozen** (written out in `src/sim/noise.hpp`): lattice hash, 16-entry gradient table, quintic fade, blend order. Changing any of it changes all generated terrain and breaks golden hashes. Pinned values in `tests/test_noise.cpp` come from a separate Python version written from the header (not committed).
- **Noise range:** |n| <= sqrt(2)/2 for a single octave.
- **For S6:** drop or fade out fBm octaves with wavelength below 2·dx (Nyquist).
- **Images are north-up:** image row 0 is `j = ny−1`. `write_pgm16` flips rows itself; callers of `write_png8` must build their buffer north-up.
- **PGM sample meaning:** `value = offset + scale * code`. Quantising doubles to codes (choosing scale and offset) is S6 work.
- **Sidecar:** same path with `.toml` (`pgm16_sidecar_path()`), table `[pgm16]` with `file`, `nx`, `ny`, `scale`, `offset`, `dx_m`, `origin_x_m`, `origin_y_m`, `row_order = "north_up"`.
- **Python `read_pgm16`** returns file order, shape `(ny, nx)`: field cell `(i, j)` is `arr[ny-1-j, i]`.
- Tests that write files use `LM_TEST_TMP_DIR` (in the build tree), with a unique file name per test case.

## Next action

S5: config reader (strict TOML subset, errors with line numbers, unknown keys are errors, units in key names, `configs/default.toml`).

## Open questions

None.
