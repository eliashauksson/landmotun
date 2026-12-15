# Model card: initial terrain (fBm noise)

Code: `src/sim/noise.hpp`, `src/sim/terrain.hpp`. Both headers hold the exact, frozen definitions. This card summarises them.

## Purpose

A starting surface for later processes (routing, erosion). It sets `bedrock`; `sediment` starts at zero.

**It is not a physical model.** Nothing in it represents uplift, rock, water or erosion. It has no drainage logic: pits, basins and their lakes fall where the noise puts them. Erosion (M3 onwards) is meant to supply the physics.

## Method

Fractal Brownian motion (fBm): a sum of octaves of 2D gradient noise (own implementation, after Perlin 2002).

    z(x, y) = relief_m * F / A
    F = sum of a_k * noise(x / l_k + ox_k, y / l_k + oy_k, seed_k)   over kept octaves
    A = sqrt(2)/2 * sum of a_k                                        over all configured octaves
    l_k = base_wavelength_m / lacunarity^k
    a_k = gain^k

(The code gets `l_k` and `a_k` by repeated division and multiplication.) Each octave has its own noise seed and a fractional lattice offset `(ox_k, oy_k)`, drawn from `seed`. The offsets stop the octaves' zero points from lining up.

`x`, `y` and `z` are in metres. Heights are evaluated at cell centres; the map's south-west corner is at (0, 0).

## Parameters (`[terrain]`)

| Key | Unit | Effect |
|---|---|---|
| `seed` | – | Picks the landscape. |
| `base_wavelength_m` | m | Lattice spacing of the largest octave, and so the size of the largest landforms. |
| `relief_m` | m | Scales all heights. A bound: `\|z\| <= relief_m`. **Not** the height range of a typical map. |
| `octaves` | – | How many scales are summed. Also changes `A`, rescaling all heights: slightly at a small `gain`, strongly at a `gain` near 1. |
| `lacunarity` | – | Wavelength ratio between octaves, > 1. |
| `gain` | – | Amplitude ratio between octaves, in (0, 1]. Higher is rougher. |

## Valid range

**Accepted values.** The config reader rejects anything else. The accepted values are defined in `parse_config` (`src/io/config.cpp`); this table and the app's help table (`src/io/settings_help.cpp`) copy them. Numbers must be finite.

| Key | Accepted |
|---|---|
| `[map] width_m` | > 0 |
| `[map] nx`, `ny` | integers, 2 to 16384 |
| `[terrain] seed` | integer, 0 to 2^63 − 1 |
| `[terrain] base_wavelength_m` | > 0 |
| `[terrain] relief_m` | ≥ 0 (0 gives a flat map) |
| `[terrain] octaves` | integer, 1 to 32 |
| `[terrain] lacunarity` | > 1 |
| `[terrain] gain` | > 0 and ≤ 1 |

The cell size is `dx = width_m / nx`. Cells are square, so the map is `ny * dx` from south to north.

**Accepted is not the same as tried.** There are no upper limits on lengths or `lacunarity`, and extreme values have not been studied. The noise itself throws `std::invalid_argument` if a position divided by an octave's wavelength is not finite or reaches 2^52 in magnitude. `lmcli` has generated a 16384² map (about 4 minutes and 18 GiB of memory with the M4 layers, including writing the files; S37).

## What heights to expect

Measured on 200 seeds (0–199) of `configs/default.toml` at 256², as fractions of `relief_m`. The default 51.2 km map is two base wavelengths across.

| Quantity | Median | 5–95 % of seeds | All seeds |
|---|---|---|---|
| Standard deviation of height | 0.17 | 0.14 – 0.21 | 0.12 – 0.23 |
| Largest \|z\| on the map | 0.50 | 0.40 – 0.60 | 0.33 – 0.68 |
| Share of the map below 0 m | 49 % | 35 – 62 % | 25 – 79 % |

With `relief_m = 1500`, a typical map therefore reaches about ±750 m, with a standard deviation of about 250 m. Other parameters give other fractions.

## Resolution

- **Nyquist rule:** octaves with `l_k < 2 dx` are left out; `l_k == 2 dx` is kept. The grid cannot represent shorter waves, and sampling them would alias.
- The height at a point depends on `dx` only through which octaves are kept. Changing the cell count at a fixed map width therefore resamples the same landscape, adding or removing only the finest detail.
- `A` counts the left-out octaves too, so large landforms keep their height on coarse grids.
- If `base_wavelength_m < 2 dx`, no octave is kept and the map is flat. `lmcli generate` warns.
- An octave at exactly `2 dx` is kept but is barely resolved: about two samples per lattice cell.

## Reproducibility

The same config gives bit-identical heights in the `debug` and `release` presets on the development machine. A golden hash test (256², `tests/test_terrain.cpp`) pins this. It and several point values were first computed by a separate Python implementation written from the header definitions, which is not committed. Other compilers and CPU architectures have not been tried.

## Tests

Run with `ctest --preset debug` and `ctest --preset release`.

| What is checked | Test file |
|---|---|
| Pinned lattice hashes and noise values | `tests/test_noise.cpp` |
| Noise: same output in any order, zero at lattice points, bounded by sqrt(2)/2, small steps give small changes, matching first and second derivatives across lattice lines, independent of cell count | `tests/test_noise.cpp` |
| Gradient table: 16 evenly spaced unit vectors, used about equally; different seeds differ; no x–y symmetry; bad input rejected | `tests/test_noise.cpp` |
| Pinned octave draws and fBm heights; golden hash of a 256² map (config written in the test) | `tests/test_terrain.cpp` |
| The seed decides the map; `\|z\| <= relief_m` (5 seeds at 128²); zero relief is flat | `tests/test_terrain.cpp` |
| Nyquist rule at exactly `2 dx`; height depends on `dx` only through the kept octaves; flat map when `base_wavelength_m < 2 dx` | `tests/test_terrain.cpp` |
| No forced zeros on the base wavelength grid; grid layout and cell centres; invalid arguments rejected | `tests/test_terrain.cpp` |

No test covers whether the terrain looks right. The noise and terrain images were checked by eye (S4, S6), including the same map width at different cell counts. The height statistics above are measurements, not tests.

## Limits

- Statistically alike everywhere and in all directions at large scale: no mountain belts, valleys or coastlines with a geological cause.
- Gradient noise on a square lattice keeps some weak grid-direction structure.
- Slopes are not limited by any material property.
- For a run, the starting ground fixes more than its look: the coast that the uplift map is made from, the share of sea, and the heights of the map's dry edge cells, which never move. After 1 Myr of the default run, seeds 2 and 3 end with a mean height 9 to 21 % below seed 1's (`docs/studies/accuracy-review.md`).
- Valid for any cell size numerically, but meaningful only as an initial condition at the scales the later processes resolve.

## Outputs of `lmcli generate`

| File | Content |
|---|---|
| `ground.pgm` + `ground.toml` | 16-bit heights of the ground (bedrock plus sediment), `z = offset + scale * code`. Error at most `scale / 2` (about 1 cm for a 1400 m range). |
| `hillshade.png` | Lambert shading with Horn slopes, sun from 315° at 45°, true vertical scale, no cast shadows. Outermost cells are flattened. |
| `colour.png` | Colour ramp from the map's lowest to highest point, times the hillshade. Colours say nothing about sea level. |
| `config.toml` | The full config, with the program version in a comment. Running it again reproduces the map with the same program. |
| `world.lmsnap` | Only with `--save`: the world (`bedrock` and `sediment` as float64, time, RNG state, config text). Format: `src/io/snapshot.hpp`. |

The app's Save writes the same snapshot format. Its Export writes the other files through the same function as `lmcli` (`write_exports`), and for a world that holds sediment `sediment.pgm` + `sediment.toml`, its thickness. A new world has none.

## References

- Ken Perlin, "Improving Noise", SIGGRAPH 2002: the style of the gradient noise. Our lattice hash and gradient table differ (see `src/sim/noise.hpp`).
- B. K. P. Horn, "Hill shading and the reflectance map", *Proc. IEEE* 69, 1981: the slope method used by the hillshade.
