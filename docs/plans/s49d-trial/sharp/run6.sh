#!/bin/bash
# The reserve ahead with fewer tiles a frame. Results: cap2.csv. The largest map's rows are in cap.csv.
cd "$(dirname "$0")/../app"
W=~/Documents/landmotun/out/s57/look/new.lmsnap
for a in "$W 1 1 1.5 1 24" "$W 1 2 1.5 1 24" "1024 1 2 1.5 0 24" "$W 1 5 1.5 1 24" "$W 1 2 1.5 1 12"; do echo $a; done | OMP_NUM_THREADS=2 xargs -P3 -L1 sh -c 'echo "$5 a frame;$(basename $0);$(AHEAD_MOST=$5 timeout 500 nice -n 10 ../sharp/flight6 $0 $1 $2 $3 $4 || echo stopped)"' > ../sharp/cap2.csv
echo done >> ../sharp/cap2.csv
