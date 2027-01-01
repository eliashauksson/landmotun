# rep.sh N BIN CFG WORLD: how many different results in N runs of the same step
for i in $(seq $1); do $2 run $3 --from $4 --years 1000 --save /tmp/rep$$.lmsnap >/dev/null 2>&1; tail -c +4096 /tmp/rep$$.lmsnap | sha256sum; done | sort | uniq -c; rm /tmp/rep$$.lmsnap
