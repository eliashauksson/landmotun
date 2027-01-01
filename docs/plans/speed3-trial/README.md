The trial behind `speed3-plan.md`, made in the cloud on 2027-01-01. `trial.patch` applies to `main` at eaf0eab and is not for merging.

The scripts ran from `out/speed3/`, with configs made from `configs/default.toml` at 100 m cells (`n1024.toml`, `n2048.toml`, `n4096.toml`) and worlds run from them for 60 and 90 kyr (`w60`, `w90`, `big60`).

- `stages.py`: the time of each stage a step, several builds in turn
- `same.py`: whether two builds give the same fields and the same report
- `wat.py`: whether the old and new floods give the same water
- `lift.py`: a second definition, in Python, of the routing surface from the filled one
- `alone.py`: from `perf script` output, what runs while only one core is busy
- `var.py`: passes, time and land with another tolerance, longer steps or 32-bit numbers (`LM_TOL`, `LM_START`, `LM_F32`, `LM_TALK` and `LM_TOUCH` are the patch's switches)
