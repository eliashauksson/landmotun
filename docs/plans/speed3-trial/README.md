The trial behind `speed3-plan.md`, made in the cloud on 2027-01-01. `trial.patch` applies to `main` at eaf0eab and is not for merging.

The scripts ran from `out/speed3/`, with configs made from `configs/default.toml` at 100 m cells (`n1024.toml`, `n2048.toml`, `n4096.toml`) and worlds run from them for 60 and 90 kyr (`w60`, `w90`, `w160`, `big60`).

- `stages.py`: the time of each stage a step, several builds in turn
- `same.py`: whether two builds give the same fields and the same report
- `wat.py`: whether the old and new floods give the same water
- `lift.py`: a second definition, in Python, of the routing surface from the filled one
- `alone.py`: from `perf script` output, what runs while only one core is busy
- `var.py`: passes, time and land with another tolerance, longer steps or 32-bit numbers (`LM_TOL`, `LM_START`, `LM_F32`, `LM_TALK` and `LM_TOUCH` are the patch's switches)
- `err.py`: the error of one step against a nearly exact solve, for each way to make fewer passes
- `rep.sh`: how many different results the same step gives when it is run many times
- `where.py`: where two worlds differ
- `one.sh`, `stat.py`: whole runs of three seeds, each way, and how their land differs
- `ten.sh`: passes and the erosion's time over ten steps of 4096²

More switches: `LM_ACC=aitken LM_CAP=0 LM_LOW=.9 LM_TOL=1e-5` is the corrected passes of 3b, `LM_NEAR` the 1 cm of the routing, `LM_HASH=1` prints what the routing gave.

Made for 3a's hand-over: `measure.sh` with `measure.py`, a step before and with 3a on the laptop, from worlds at 60 and 160 kyr, with the peak memory and the check that the land is the same.
