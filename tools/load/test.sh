#!/bin/bash
# WSL: readahead.c on the PC, address and thread sanitizers. test.sh DIR_OF_readahead.c
P="/mnt/g/Crazy Taxi 3"; D=${1:-$P/src/dc/viewer}; W=~/dc/load/t; mkdir -p $W; cd $W; I="$P/build/disc/load_base/track03.iso"; [ -f "$I" ] || I="$P/build/disc/gdi/track03.iso"
set -o pipefail; bad=0
head -c 32768000 "$I" > i.iso
for s in address,undefined thread; do gcc -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=$s -I"$P/tools/load/pc" -I"$D" "$P/tools/load/readahead_test.c" "$D/readahead.c" -o t_$s -lpthread || exit 1
for k in 1 2 3; do for m in 6000 1000; do echo "== $s seed $k limit $m"; timeout 300 setarch -R ./t_$s i.iso $k $m | tail -${T:-2} || bad=1; done; done; done
echo "failed runs: $bad"; exit $bad
