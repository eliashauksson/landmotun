#!/bin/bash
# ab.sh WORLD CONFIG YEARS: base and trial in turn: stages and whether the worlds are the same
cd /home/user/landmotun/out/onecore
B=/home/user/landmotun/build/release/bin/lmcli; T=/home/user/landmotun/out/onecore/t2/build/release/bin/lmcli
for r in $(seq ${R:-1}); do for w in base trial; do b=$B; [ $w = trial ] && b=$T
$b run $2 --from $1 --years $3 --save $w.lmsnap > $w.txt 2>&1 || echo "$w failed"; sed -n '/time per stage/,$p' $w.txt | grep -E "^  [a-z]" > $w.$r.st; done; done
paste $(for r in $(seq ${R:-1}); do echo base.$r.st trial.$r.st; done) | awk '{printf "%-11s",$1; for(i=2;i<=NF;i+=2) printf "%8s",$i; print ""}'
../../tools/.venv/bin/python ../speed3/cmpw.py base.lmsnap trial.lmsnap
