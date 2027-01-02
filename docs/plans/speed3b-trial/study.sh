cd /home/user/landmotun/out/speed3b
one(){ nice ./$2 run runs/$1.toml --years 300000 --save runs/$1-$2.lmsnap > runs/$1-$2.txt 2>&1 || echo "$1 $2 FAILED"; echo "$1 $2" >> runs/done; }
export -f one; for s in 1 2 3 4 5 6 7 8; do for b in old new old6; do echo $s $b; done; done | xargs -P2 -L1 bash -c 'one $0 $1'
echo all >> runs/done
