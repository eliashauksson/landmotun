#!/bin/bash
cd "$(dirname "$0")/app"
for n in 1024 4096; do LM_TRIAL_SPREAD=1 python3 tools/python/run_beside.py build/release/bin/landmotun --config ../flight-$n.toml --frame-times > ../spread-$n.txt 2>&1; echo "exit $? for $n" >> ../spread-$n.txt; done
uptime >> ../spread-4096.txt
