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
| `octaves` | – | How many scales are summed. Also changes `A`, slightly rescaling all heights. |
| `lacunarity` | – | Wavelength ratio between octaves, > 1. |
| `gain` | – | Amplitude ratio between octaves, in (0, 1]. Higher is rougher. |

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

## Limits

- Statistically alike everywhere and in all directions at large scale: no mountain belts, valleys or coastlines with a geological cause.
- Gradient noise on a square lattice keeps some weak grid-direction structure.
- Slopes are not limited by any material property.
- Valid for any cell size numerically, but meaningful only as an initial condition at the scales the later processes resolve.

## Outputs of `lmcli generate`

| File | Content |
|---|---|
| `bedrock.pgm` + `bedrock.toml` | 16-bit heights, `z = offset + scale * code`. Error at most `scale / 2` (about 1 cm for a 1400 m range). |
| `hillshade.png` | Lambert shading with Horn slopes, sun from 315° at 45°, true vertical scale, no cast shadows. Outermost cells are flattened. |
| `colour.png` | Colour ramp from the map's lowest to highest point, times the hillshade. Colours say nothing about sea level. |
| `config.toml` | The full config, with the program version in a comment. Running it again reproduces the map with the same program. |
