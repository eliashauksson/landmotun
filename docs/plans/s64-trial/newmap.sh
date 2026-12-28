#!/usr/bin/env bash
# How long a new map of 4096^2 cells takes with the old and the new default, on 10 and 51.2 km.
cd "$(dirname "$0")"
for w in 10000 51200; do for n in old new old new; do
    begun=$(date +%s.%N); ../../build/release/bin/lmcli route map-$n-$w.toml > /dev/null
    echo "$n $w m: $(echo "$(date +%s.%N) - $begun" | bc) s"
done; done
