#!/bin/bash
# Frame times in flight, with the reserve ahead (+) and without, of the trial app, at 1024 and 4096. Runs alone.
cd "$(dirname "$0")/app"
for n in 1024 4096; do
  LM_TRIAL_FLIGHT=1 python3 tools/python/run_beside.py build/release/bin/landmotun --config ../flight-$n.toml --frame-times > ../times-$n.txt 2>&1
  echo "exit $? for $n" >> ../times-$n.txt
done
uptime >> ../times-4096.txt
