# Status

Read this first after a break. Claude updates it at the end of every step.

## Current step

None in progress. M0 is complete (tag `m0`); M1 is under way. Next: S7.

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
- S5: config reader. 72 tests, passing in debug and release.
  - `lm::toml::parse(text, source)` (`src/io/toml_subset.hpp`, which lists the subset). Everything it accepts is valid TOML 1.0 that Python's `tomllib` reads identically; checked once with about 300,000 random inputs (script not committed).
  - `lm::Config` (`MapConfig` with `dx_m()`, `TerrainConfig`) as plain structs in `src/core/config.hpp`.
  - `lm::parse_config(text, source)` and `lm::load_config(path)` (`src/io/config.hpp`). Errors are `lm::ConfigError` with `source()` and `line()` (0 = no line).
  - `configs/default.toml`.
- S6: terrain generation. 99 tests, passing in debug and release. Images checked by eye.
  - `lm_sim`: `fbm_octaves`, `fbm_kept_octaves`, `fbm_height_m`, `generate_bedrock` (`sim/terrain.hpp`); `World { bedrock, sediment }` with `elevation()`, and `generate_world(config)` (`sim/world.hpp`); `hillshade` (`sim/hillshade.hpp`).
  - `lm_io`: `quantise16`, `write_height_pgm`, `grey_pixels`, `colour_pixels`, `write_grey_png`, `write_colour_png` (`io/preview.hpp`). They take `Field2D`, so the app can reuse them.
  - `lm::format_config(config, header_comment)` writes a config that `parse_config` reads back to an equal `Config`. `toml_float` and `toml_string` are now in `io/toml_write.hpp`.
  - `lmcli generate <config> --out <dir>` writes `bedrock.pgm` (+ `.toml`), `hillshade.png`, `colour.png`, `config.toml`.
  - Golden bedrock hashes, the same in both presets: 256², seed 7 (inline config in `tests/test_terrain.cpp`) `a485ae217d71aba7`; `configs/default.toml` as of S6 `90f268b890dfa4eb` (not tested). The 256² hash and the pinned point values were reproduced by a separate Python version written from the headers (not committed).
  - Model card `docs/models/terrain-noise.md`.

## Conventions (later steps depend on these)

- **The noise definition is frozen** (written out in `src/sim/noise.hpp`): lattice hash, 16-entry gradient table, quintic fade, blend order. Changing any of it changes all generated terrain and breaks golden hashes. Pinned values in `tests/test_noise.cpp` come from a separate Python version written from the header (not committed).
- **Noise range:** |n| <= sqrt(2)/2 for a single octave.
- **Every config key is required**; there are no defaults in C++. A step that adds keys must also update every file in `configs/`. A new key goes in the struct, in the key list (schema) in `src/io/config.cpp`, in `parse_config` with its range check, and in `format_config`.
- **The fBm definition is frozen** (written out in `src/sim/terrain.hpp`): octave draws, offsets, the Nyquist rule (octaves with wavelength < 2·dx are left out), and normalisation over all configured octaves. Changing it changes all generated terrain.
- **`relief_m` is a bound** (|z| <= relief_m), not the typical height range. With default settings, maps typically reach 0.5·relief_m, with a standard deviation of 0.17·relief_m. The share below 0 m is 49 % at the median but 25–79 % across 200 seeds (matters for sea in S14 and S16). The user kept this mapping after seeing these numbers.
- **Hillshade:** sun azimuth clockwise from north (default 315°, altitude 45°). Edge cells replicate neighbours. S9's shader should match it.
- **PGM quantisation:** offset = min, scale = (max − min)/65535; scale 1 for a flat field.
- **For S7:** the config text embedded in a snapshot is a record only. Loading restores state from the fields and does not re-parse it, so keys added later don't break old snapshots.
- **Images are north-up:** image row 0 is `j = ny−1`. `write_pgm16` flips rows itself; callers of `write_png8` must build their buffer north-up.
- **PGM sample meaning:** `value = offset + scale * code`.
- **Sidecar:** same path with `.toml` (`pgm16_sidecar_path()`), table `[pgm16]` with `file`, `nx`, `ny`, `scale`, `offset`, `dx_m`, `origin_x_m`, `origin_y_m`, `row_order = "north_up"`.
- **Python `read_pgm16`** returns file order, shape `(ny, nx)`: field cell `(i, j)` is `arr[ny-1-j, i]`.
- Tests that write files use `LM_TEST_TMP_DIR` (in the build tree), with a unique file name per test case.

## Next action

S7: snapshots (`.lmsnap` format, `lmcli generate --save`, `lmcli info`, Python `read_snapshot()` and `inspect_snapshot.py`).

## Open questions

None.
