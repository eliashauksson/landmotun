# Model card: valley floors

How wide the floor of a river's valley is, and how the ground beside the river comes down to it. Exact definition: `src/sim/floors.hpp` (VALLEY FLOORS). The rivers themselves are in [`stream-power.md`](stream-power.md). On by default since S57.

## Purpose

A river does more than cut down: it swings from side to side, wears its valley walls back and leaves a flat floor. On cells of 100 m that is narrower than a cell for most rivers, so the model keeps the width as a number of its own, for every river cell that drains 1 km² or more. Only where the width is more than a cell does the ground show it.

## The law

Turowski, Bufe & Tofelde 2024. A river moves rock sideways at the capacity `q_L` (m² a year for each metre of valley), and a wall of height `H` steps back at `q_L / H`. While the river sweeps the floor, the ground rises beside it, or the bed sinks, at the rate `U`. The width settles where both balance (their Eq. 11, which is their Eq. 15 with nothing coming off the walls):

    W = W_C + (q_L / U) ln(1 + U (W_0 - W_C) / q_L)

`W_C` is the river's own width and `W_0` the width of the belt it would sweep on open ground, with no walls: `W_0 - W_C` is a fixed number of depths of the full river (2025, Eq. 4). So a river that cuts down fast has a narrow floor, and one that does not cut down has the whole belt.

The floor grows towards that width as in Turowski et al. 2025 (Eqs. 11 to 13), with the time

    tau = (W_0 - W_C) H / q_L

which a step follows exactly, however long it is, for the wall and the cutting rate of that step.

## Values

| Quantity | Soft rock | Hard rock | From |
|---|---|---|---|
| `q_L = a A`, `a` per year | 7.0e-10 | 2.8e-10 | set in S64 (below). Tian Shan fits (2024, Table 3) converted to our area law span 1.2e-10 to 3.4e-10, so **the soft rate is twice the fastest fit** and the hard rate lies inside |
| `W_0 - W_C`, in depths of the full river | 321 | 321 | a flume experiment (2024, Eq. 8 and Table 3); the theory of meanders gives 500 (2025, Eq. 44) |
| Depth | `0.27 (5 Q)^0.39` m, at most 10 | | Moody & Troutman 2002; 5 times the mean flow stands for a full river |
| `W_C` | `7.2 Q^0.5` m | | Moody & Troutman 2002 |

**Why the soft rate lies outside the fits.** Since S64 the sea falls and rises by default. While it falls rivers cut about twice as fast, and a floor narrows with that. With both rates at the top of the fits, 3.4e-10, seed 1 has too few wide floors (25.9 % of those under rivers draining 100 to 300 km², where 30 are asked). So S64 raised both rates and kept their ratio of 2.5 (`docs/studies/s64-values.md`).

Until S64 the rates were 3.0e-10 and 1.2e-10, for a sea that stays: S57 set the soft one to meet all four M4e checks. At 3.4e-10, 62.6 % of seed 2's floors under rivers draining 100 to 300 km² were at least 100 m wide (limit 60 %). Both runs used 1024² cells of 100 m, 1000 yr steps to 500 kyr, `k = 1.5e-5` and `k_sediment = 3.75e-5`.

## What is our own

- **Hard rock at the narrow end.** The paper's rivers all run in weak rock. That hard rock takes the lower flux is an assumption; the user chose it over wide floors everywhere (2026-12-21).
- **The belt goes with each river's depth.** The paper fits one belt to all rivers of a mountain front, 495 and 971 m, and says that this is a mean over rivers of very different size. With one fixed belt every brook on a plain gets a floor a kilometre wide (tried; turned down by the user, 2026-12-24).
- **The wall's height.** The ground is read 200 m beyond the floor's edge on both sides, at right angles to the river, and the wall is the share of that rise that a floor of this width cuts into a V-shaped valley. It is at least the river's depth. The distance is fixed in metres, so that the wall does not grow as cells get smaller. The 200 m have no source.
- **The whole wall counts.** The paper takes the river's depth off it in a valley with walls (2025, Eq. 18), which fails where the wall is hardly higher than the water. Keeping it makes our floors grow slightly slower.
- **The cutting rate is a mean over about 10 000 years.** What one step cuts jumps from step to step, most of all in steps of 5000 years.
- **Hard rock counts only where it can be reached:** where the sediment on the bed is at least as thick as the wall is high, the river widens as in soft rock.
- **A floor's cells count as river cells of the big river:** its water cuts them and carries the rock away, and what creep and landslides bring goes into its load.
- **A floor narrows at once** when the river starts to cut down faster or meets hard rock. The ground it leaves stays behind as a terrace.
- **A river that moves to ground outside its floor** starts there with its own width.
- **The width stays with the ground.** A cell under a floor stores its river's width, so a river that moves inside its floor keeps it. A cell under a lake keeps the width it had: many large rivers lie under shallow water for a while.

## Limits

- The widths act one step late: a step's floors are those of the step before.
- The belt is at most 5000 depths in the settings, ten times the theory's. Every step looks at all cells under every floor, so far wider belts would make it very slow.
- A floor cell can drain into a small lake that spills over a hillside. What such a lake has no room for then crosses 1 to 4 hillside cells to the next river without settling. It is rare (at most 34 of 54 474 floor cells in the study's worlds) and no rock is lost.
- The simulated ground shows floors only from about 150 to 200 m at cells of 100 m. The stored width has no such limit, and the 3D view draws it in the ground between the cells (THE FLOOR, `src/detail/ground.hpp`).
- **The law is too even.** Real floors open and close along a river far more than ours: landslides, fans from the side and small changes in the rock are not in it.
- Rock that comes off the hillsides does not hold the walls back (`q_H = 0`), although the paper has a term for it. With our hillsides' supply that term would leave no floor anywhere; the fitted values hold it already (`docs/research/valley-floors.md`, section 5).
- The model has one river line in a floor. It does not braid or meander.
- The values are fits to a few valleys and one flume. Nothing measured them for this map.
