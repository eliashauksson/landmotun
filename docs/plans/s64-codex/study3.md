# Task: replace the times in docs/studies/s64-values.md

Change only the section "Time and memory" and, in "What remains unknown", what these facts touch. The program became faster since the text was written; state only how it is now. No longer than before. Do not run or build anything.

Laptop, eight threads, on mains, 4700 MHz limit; other programs used about one core, so single steps differ by up to a fifth. "Old default" is that of S57, run with the same program. Medians of three runs, in turn.
- New map at 4096 x 4096 cells: 51.2 km 3.2 s (old default 3.5); 10 km 2.5 s (old default 3.2). The ground under the sinking is smoothed in blocks of cells where cells are 25 m or smaller, so it costs next to nothing.
- One step of 1000 yr at 4096 x 4096 cells of 100 m, each default from its own world of 60 kyr: 4.6 s against 3.6 (lowest 4.1 against 3.5), so 28 % longer by the median and 18 % by the lowest. Erosion is 1.65 s against 1.12. `lmcli run` peaks at 3.62 GiB against 3.57.
- The same at 1024 x 1024 cells of 100 m over 200 kyr (one run each, in turn, pieces of 10 kyr): first cycle 0.200 s a step for both, second cycle 0.196 s against 0.214, 8 % shorter.
- 60 kyr is a costly moment: the sea has fallen to -90 m in a young world. Steps at 4096 x 4096 after 60 kyr and the app's memory were not measured. Why the difference is larger at 4096 x 4096 than at 1024 x 1024 isn't known.
Remove the finer table by pieces of the cycle and the comparison with S62's 12 %.
