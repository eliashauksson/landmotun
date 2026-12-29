#!/bin/bash
# The reserve ahead: each flight a run of its own, four at a time, at low priority. Results: ahead.csv
# way;lead;start;made per frame;share coarser %;worst %;levels;frames of 420;needed;needed ahead;ms of the reserve's choice
cd "$(dirname "$0")/../app"
W=~/Documents/landmotun/out/s57/look/new.lmsnap
for way in 1 2 5 6; do for how in none 0.5 1 1.5; do echo "$W 1 $way $how 1"; echo "1024 1 $way $how 0"; done; done > ../sharp/jobs.txt
echo "4096 1 1 none 0" >> ../sharp/jobs.txt; echo "4096 1 1 1 0" >> ../sharp/jobs.txt; echo "4096 1 6 1 0" >> ../sharp/jobs.txt
OMP_NUM_THREADS=2 xargs -P4 -L1 sh -c 'r=$(timeout 200 nice -n 15 ../sharp/flight5 $0 $1 $2 $3 $4) || r="stopped;$2;$3;$4"; echo "$(basename $0);$r"' < ../sharp/jobs.txt > ../sharp/ahead.csv
echo done >> ../sharp/ahead.csv
