#!/bin/bash
# Each way as a run of its own, two at a time, at low priority. Usage: run4.sh WORLD|N NAME
cd "$(dirname "$0")/../app"
for a in "1 0" "1 1" "1 2" "1 3" "1 4" "1 5" "0 1" "0 3"; do echo $a; done | xargs -P2 -L1 sh -c 'timeout 280 nice -n 19 ../sharp/flight4 '"$1"' $0 $1 || echo "stopped: $0 $1"' > ../sharp/$2.csv
echo done >> ../sharp/$2.csv
