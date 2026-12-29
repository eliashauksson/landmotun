# S49f: results on the laptop

2026-12-29, Iris Xe, 1920 x 1200, one job at a time.

- `run.log`, `smoke.log`, `shading.log`: the two window checks on b4287f2. Both pass.
- `times-1024.txt`, `times-4096.txt`: the full `--frame-times` on b4287f2, with 4 samples a pixel. Every movement in flight misses its limit.
- `samples/<case>-<cells>.txt`: only the flights, by number of samples, on a13cb73 (the branch with S64 in it) and the same two maps, which are those of S49d (`flight-1024.toml` and `flight-4096.toml`: `configs/default.toml` before S64 with that many cells). One run each, so a few ms are chance.
- `samples.patch`: the throwaway change behind `samples/`. It reads `LM_SAMPLES` and `LM_FLIGHT_ONLY`, and isn't in the program.

## Samples a pixel

Cases D and E have `terrain.vert` and `terrain.frag` of 08d9462, without `centroid`. Each cell: 95 % of the frames took at most / median, in ms. **Bold:** over the limit, 33 ms in the first four rows, 42 in the last two.

### 1024²

| movement | A: 1 sample | B: 2 samples | C: 4 samples | D: 4, old shaders | E: 1, old shaders |
|---|---|---|---|---|---|
| 61 m/s straight | 20.1 / 17.2 | 28.6 / 24.1 | **38.9** / 32.9 | **40.7** / 33.3 | 21.4 / 16.9 |
| 61 m/s turning | 26.4 / 22.6 | **38.9** / 31.0 | **51.8** / 43.3 | **53.5** / 44.0 | 31.9 / 21.9 |
| 61 m/s swinging | 18.8 / 10.8 | 26.8 / 12.4 | **35.1** / 13.1 | **36.5** / 12.9 | 18.8 / 11.0 |
| 120 m/s straight | 24.0 / 18.5 | 32.2 / 26.1 | **45.7** / 36.2 | **43.3** / 36.0 | 25.0 / 18.5 |
| loop | 33.6 / 14.5 | **45.8** / 22.7 | **54.2** / 31.9 | **59.4** / 32.5 | 33.2 / 16.5 |
| roll, pull | 32.4 / 21.4 | **44.8** / 31.4 | **66.5** / 41.8 | **62.9** / 40.9 | 31.5 / 21.4 |

### 4096²

| movement | A: 1 sample | B: 2 samples | C: 4 samples | D: 4, old shaders | E: 1, old shaders |
|---|---|---|---|---|---|
| 61 m/s straight | 26.6 / 23.5 | **42.6** / 35.4 | **51.7** / 48.5 | **51.3** / 48.7 | 26.4 / 23.8 |
| 61 m/s turning | **34.2** / 27.6 | **48.3** / 41.5 | **67.4** / 58.2 | **66.3** / 58.4 | **34.4** / 28.0 |
| 61 m/s swinging | 25.7 / 12.0 | **38.6** / 14.1 | **53.6** / 15.3 | **52.6** / 15.3 | 25.7 / 12.3 |
| 120 m/s straight | 30.3 / 25.1 | **41.9** / 36.7 | **55.7** / 50.5 | **57.0** / 50.8 | 30.4 / 25.0 |
| loop | 36.6 / 21.4 | **53.9** / 33.5 | **72.7** / 44.4 | **73.9** / 43.5 | 39.7 / 21.4 |
| roll, pull | **42.2** / 27.2 | **63.5** / 40.1 | **89.1** / 51.9 | **89.2** / 51.5 | **45.0** / 28.2 |

The samples cost the time; `centroid` costs nothing that can be measured. Two samples don't hold the limits either. With one they hold at 1024², and at 4096² two rows miss by about 1 ms or less, which is within chance. No frame lost detail in any run.

## The final version: smooth edges for the plane alone

`final/`, on 049b18b: the window checks (both pass) and the full `--frame-times`, once at 1024² and twice at 4096², as two rows missed there by less than 2 ms. 95 % of the frames took at most, in ms; **bold:** over the limit. S49d's figures leave out the plane in the first four rows; case A is the whole picture with 1 sample.

| movement | 1024²: S49d | case A | final | 4096²: S49d | case A | final | again | limit |
|---|---|---|---|---|---|---|---|---|
| 61 m/s straight | 19.6 | 20.1 | 20.6 | 25.0 | 26.6 | 31.6 | 26.8 | 33 |
| 61 m/s turning | 25.7 | 26.4 | 32.7 | 31.7 | **34.2** | **33.9** | **34.5** | 33 |
| 61 m/s swinging | 17.8 | 18.8 | 18.3 | 24.8 | 25.7 | 26.3 | 26.0 | 33 |
| 120 m/s straight | 21.8 | 24.0 | 22.4 | 28.0 | 30.3 | 32.0 | 30.9 | 33 |
| loop | 32.7 | 33.6 | 32.1 | 35.1 | 36.6 | 36.0 | 36.2 | 42 |
| roll, pull | 29.8 | 32.4 | 29.8 | 40.6 | **42.2** | **42.1** | **42.0** | 42 |

At 1024² every limit holds, turning only just. At 4096² turning misses by 0.9 and 1.5 ms, and "roll, pull" by 0.2 and 0.01 ms. No frame lost detail.
