The trial behind `speed3e-plan.md`, made in the cloud on 2027-01-02. `trial.patch` applies to `main` at 1598077 and is not for merging: its fans allocate during a step.

- `ab.sh`: the stages with today's program and the trial's in turn, and whether the worlds are the same
- `mem.sh`: a step's time and the peak memory, as it is and with the allocator told to keep what is freed
- `peak.py`: runs a program and prints its peak memory and page faults
- `alone.py` (in `speed3-trial/`) reads what runs while only one core is busy from `perf script -F tid,time,ip,sym`

The scripts ran from `out/onecore/`, with the configs and worlds of `speed3-trial/README.md`.
