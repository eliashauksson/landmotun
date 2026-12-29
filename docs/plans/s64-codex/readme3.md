# Task: replace two old times in README.md

Change only these two places, no longer than before. State only how it is now. Do not run or build anything.
1. In the part on uplift: "Generating 4096² cells (laptop, 8 threads) takes 11 s at 51.2 km, just over a minute at 10 km, 3 s without sinking." Now: about 3 s at 51.2 km and at 10 km, with or without sinking.
2. The bullet "S64 (laptop, 8 threads, 4096²) took 5.1 s per step versus 3.5 s (+46 %)". Now: 4.6 s a step against 3.6 s with the default before S64 (medians of three, +28 %), at 60 000 years with the sea at -90 m. `lmcli run` peaks at 3.6 GiB with both. At 1024² steps took as long as before over the first 100 000 years and 8 % less over the second.
