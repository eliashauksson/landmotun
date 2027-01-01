# one.sh SEED YEARS WAY
case $3 in today) ;; loose) export LM_TOL=1e-3;; strict) export LM_TOL=1e-6;; corr) export LM_ACC=aitken LM_CAP=0 LM_LOW=.9 LM_TOL=1e-5;; esac
b=./lmcli-n; [ $3 = today ] && b=./lmcli-old
nice $b run d$1.toml --years $2 --save runs/$1-$3.lmsnap > runs/$1-$3.txt 2>&1 || echo FAIL $1 $3
