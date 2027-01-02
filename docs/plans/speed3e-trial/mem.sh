#!/bin/bash
# mem.sh WORLD CONFIG YEARS: base, and base with glibc told to keep what is freed: step times and peak memory
B=/home/user/landmotun/build/release/bin/lmcli
for r in 1 2; do for w in plain keep; do
G=; [ $w = keep ] && G=glibc.malloc.mmap_max=0:glibc.malloc.trim_threshold=8000000000:glibc.malloc.top_pad=67108864
GLIBC_TUNABLES=$G python3 peak.py $B run $2 --from $1 --years $3 --save m.lmsnap > m.txt 2> m.err
echo "$w $(tail -1 m.err | awk '{printf "peak %.0f MiB, faults %d",$1/1024,$3}') $(sed -n '/time per stage/,$p' m.txt | grep -E '^  [a-z]' | sed -E 's/^  ([a-z]+) */\1 /' | awk -v n=$(($3/1000)) '{a[$1]=$2; if($1!="fill")s+=$2} END{printf "step %.0f ms; setup %.0f erosion %.0f routing+order %.0f floors %.0f diffusion %.0f handover %.0f drainage %.0f",1000*s/n,1000*a["setup"]/n,1000*a["erosion"]/n,1000*(a["routing"]+a["order"])/n,1000*a["floors"]/n,1000*a["diffusion"]/n,1000*a["handover"]/n,1000*a["drainage"]/n}')"
done; done
