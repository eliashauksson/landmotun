# Task: bring README.md up to date with the new default

Reader: someone who may try the program. Add at most 150 words in all; shorten where a statement is replaced. Change only what these facts touch.

## What changed
Since S64 a new map has, by default, low ground that sinks and a sea that falls by 120 m over 80,000 years, rises over 10,000 and stays high for 10,000, then starts over. Saved worlds go on as they were. Every seed gives another world than before.

| Key | Before | Now |
|---|---|---|
| `[uplift] sinking_share` | 0 | 0.5 |
| `[sea] fall_m` | 0 | 120 |
| `[valley_floors] soft_rate_per_yr` | 3.0e-10 | 7.0e-10 |
| `[valley_floors] hard_rate_per_yr` | 1.2e-10 | 2.8e-10 |
| `[erosion] k_sediment` | 3.75e-5 | 4.2e-5 |

## Statements to correct
- **Features, "Follow the rock":** "New maps can also have sinking ground, off by default." It is on now, and so is the moving sea.
- **The overlay of uplift:** "Nothing sinks here." The new picture shows ground that sinks, in purple.
- **Configuration, `[sea]`:** `fall_m` has 120 m as default; 0 is a fixed sea.
- **Configuration, `[uplift]`:** `sinking_share` 0.5 by default. The two fade distances act only at 0.
- **`[erosion]`:** sediment's erodibility is 2.8 times the soft rock value, not 2.5.
- **Upgrading a config:** `git show 2fb7f93:configs/default.toml` is the default from S57 until S64 and gives its worlds bit for bit; `33a1ba7` stays for the ones before S57.
- **"The sea still fills":** true only with a fixed sea and nothing sinking (`sinking_share` and `fall_m` 0). On the new default map the sea shrinks slowly, at high sea from 27.5 % of the map at 97,000 years to 21.3 % at 497,000 and 19.7 % at 997,000. On maps of 102.4 km it keeps 95 to 103 % of its size (seeds 1 to 3).
- **"Sea level. By default the sea stays at 0 m"** and **"At `sinking_share` 0 (default), nothing sinks":** both describe the setting 0, no longer the default.
- **"Today's defaults ... pass all four checks" (S57):** the new ones do too (docs/studies/s64-values.md). Seeds 1/2/3 at 102.4 km: floors of 100 m or more 39.0/55.1/48.9 % (target 30 to 60), straight reaches 3.4/4.8/3.9 % and 3.3 % on dried lakes (at most 5), room, slope and gravel to braid 16.6/21.2/16.7 % (at least 15).
- **"Seed 1, one change":** straight reaches on low ground and dried lakes 18.0 and 18.1 % at 200 m cells, 5.7 and 4.3 % at steps of 500 years. At 5000 years 42 % of floors are wide and 13.3 % could braid. At 50 m 41.1, 0.7, 0.4 and 14.2 %: the last one misses its 15.
- **Choosing a cell size:** hillsides at 200 m are over the measured limit by 32 to 40 %, not 18 to 25.
- **Limits, new:** valley floors in soft rock widen twice as fast as any measured valley, because rivers cut faster while the sea falls. On about one large map in twenty (3 of 60 seeds tried at 102.4 km) a hollow inland keeps sinking and stays a lake with straight rivers around it; a rule for that is planned.
- **Files:** a new world is saved as version 3 by default, which programs from before S62 refuse.
- **Roadmap:** sinking ground and the moving sea are on by default. Left in this milestone are the hollows inland and its closing review.
- **Studies:** add the S64 study with its command (docs/studies/s64-values.md). The S57 commands need `--config` with the file from `2fb7f93`.
- **New pictures of the default world:** its sea now lasts. Alt texts and captions to correct where they no longer fit: `hero-3d` (mountain ridges, branching valleys, narrow sand-coloured plains and a wide sea behind them), `map-eroded` (rivers cutting through hills between three bays of sea), `overlay-uplift` (orange inland, light grey towards the coast and purplish grey on the plains by the sea, where the ground sinks slowly; most sinking ground lies under the sea), `overlay-sediment` (sediment on the plains by the sea), `app-3d` (the bar now also has the sea's level, "sea 0 m", and below it "falling, 80,000 yr left"), `valley-floor` (another valley: a river winds on a pale gravel floor about 120 m wide between green hills with grey bluffs). The largest rivers drain 211 km2, not 340. `new-map`, `worlds` and `flying` are unchanged.
- **In the default world (seed 1, 500 000 years), measured again:** 94 % of the floors along rivers draining at least 10 km2 are narrower than one 100 m cell ("more than nine in ten"). The widest floor is 3.0 cells (was 4.3). At detail level -3 the mean drawn height is off the cell's by 5.5 m rms (was 4.9), from 76 m too low to 50 m too high (was 48 and 51). Land beside water rises under 0.5 m above surrounding dry cells, as before. "Bluffs up to 66 m high" was measured in the default world of S57 to S64 and not again: say so.
- **`lmcli run --from`:** the config supplies the processes, so a world saved before S64 goes on under its own rules only with its own config, not with `configs/default.toml`. The app takes them from the saved world by itself.
- **Calibration figures at 2 million years** are read at the end of a high sea. While the sea falls rivers cut about twice as fast, and that was not compared with real land.
- **`speed_compare.py bits`** now compares 18 cases, one of them with a fixed sea and nothing sinking.
- **Times and memory** (laptop, 8 threads, 4096 x 4096 cells). Correct these places:
  - "Creating a 4096 x 4096 cell map with sinking takes about 10 s extra ... Steps take as long as before": a new map takes 11 s on the default 51.2 km and just over a minute on 10 km, 3 s with nothing sinking.
  - Beside the S57 comparison of steps, add S64's: at 60,000 years, with the sea at -90 m, a step took 5.1 s instead of 3.5 (46 % longer). On a 1024 x 1024 map steps were 6 % longer over the first 100,000 years and 12 % shorter over the second. Peak memory of `lmcli run` stayed the same (3.5 GiB).
  - "The app's figures at 4096² are for today's default": they are for the default from S57 to S64 and were not measured again. The same holds for the intervals between pictures and the frame times at 4096².
