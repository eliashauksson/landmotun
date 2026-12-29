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
- **Times and memory:** TO BE FILLED IN on the laptop.
