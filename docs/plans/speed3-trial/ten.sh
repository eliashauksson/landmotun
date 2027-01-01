case $1 in corr5) export LM_TOL=1e-5;; corr35) export LM_TOL=3e-5;; corr4) export LM_TOL=1e-4;; loose) export LM_TOL=1e-3;; esac
case $1 in corr*) export LM_ACC=aitken LM_CAP=0 LM_LOW=.9;; esac
./lmcli-n run n4096.toml --from big60.lmsnap --years 10000 --save /tmp/l.lmsnap > /tmp/ten.txt; echo $1 $(grep -ohE "passes per.*most" /tmp/ten.txt) $(grep "^  erosion" /tmp/ten.txt)
