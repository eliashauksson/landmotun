# chain.sh RULE CONFIG START FROM_KYR TO_KYR PREFIX : one step at a time, each kept
cd /home/user/landmotun/out/s65a; export LM_BANK=$1; p=$3
for t in $(seq $(($4+1)) $5); do ./${BIN:-lm1} run $2 --from $p --years 1000 --save $6-$1-$t.lmsnap --routing > $6-$1-$t.log 2>> $6-$1.err || exit 1; p=$6-$1-$t.lmsnap; done
