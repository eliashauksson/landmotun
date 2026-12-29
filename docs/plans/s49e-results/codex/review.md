1. **`apps/landmotun/view_input.cpp:284,296–298`** — If F and then 2 arrive in the same frame, `handle_typed` processes 2 before F opens the chooser. The selection is discarded, so clicking the land starts the previous plane. This is especially likely during a slow frame.

2. **`apps/landmotun/smoke_flight_checks.cpp:779–782`** — The persistence check verifies the selection immediately after Esc, then resets it manually. A regression that resets the selection whenever Fly opens would pass. Reopen Fly and start another flight without selecting a plane.

3. **`apps/landmotun/smoke_flight_checks.cpp:776`** — The jet restart check passes the restarted plane’s heading as its own expected heading. It would pass if every jet restarted facing north. It also never checks the crash location. The small-plane check at lines 711–715 verifies both against the saved crash state.

4. **`tests/test_flight.cpp:234–236`** — The no-stall check accepts a stall on the final frame. `hold` returns 20 seconds both when the predicate first succeeds on frame 1,200 and when it never succeeds. Record whether a stall occurred independently of the elapsed time.

5. **`src/io/settings_help.cpp:69–85`** — Fly help still says the user starts and flies in a small plane, gives the 60° bank limit for both planes, and describes pulling into a stall without distinguishing the jet. The new entry also says the jet never stalls, although the steep-climb test explicitly demonstrates a transient stall.
