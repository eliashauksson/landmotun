# S29 measurements (moved out of `STATUS.md` Known limits, 2026-12-06)

The full text of three Known-limits entries, kept here with its numbers. `STATUS.md` keeps one sentence of each.

## Cost of two layers at g = 0

Two layers cost time and memory also at `g = 0` (S29, on battery, `main` as built just before): with the default config `lmcli run` takes 20.1 s against 17.7 s for 300 steps at 512², and at 4096² 28.0 s against 25.6 for 5 steps, with a peak of 1.71 GiB against 1.44. In a 90 s `--play` of the app at 4096² a step took 2.1 s against 1.4 and the peak was 3.01 GiB against 2.96 (measured before the last cleanup, which made `lmcli` slightly faster). With `deposition_tolerance` 1e-4 (release, on mains power, 300 steps of the default map at 512²) the erosion stage takes 12 ms a step at g = 0, 46 at 0.1, 96 at 1 and 120 at 2, with 4.1, 8.9 and 11.2 passes on average and at most 5, 9 and 12; at 4096², 0.8 s a step at g = 0 and 9.5 s at g = 1 (13 passes, 5 steps).

## Passes and convergence of deposition

Deposition (`g > 0`) costs several passes a step, and a large `g` with a long step is refused at the pass limit; convergence is not proven for the form used (the paper's proof, `g ≤ 1` and n = 1, is for its own grid form), so it rests on the cases tried (S29). The most seen in a case that converged: 59 of the 100 allowed passes on `check-64` with n = 1, `k = 1e-4`, `g = 3`, 10 000 yr steps and no uplift, over 500 kyr (41.7 on average).

## Tolerance of the passes

The passes' tolerance is looser than `U * dt` alone would make it where the first pass moves heights by more than that (S29, `PASSES` in `sim/erosion.hpp`). Against a build with tolerance 1e-8 on the default map at 512², the first step of a new world ends within 0.11 mm (g = 0.1, 1 and 2; steps later in a run were not compared at this tolerance), and 300 kyr at `g = 0.1` within 0.75 m, no cell off by more than 1 m, mean difference 0.15 mm. Other maps and settings were not compared.
