#!/bin/bash
# WSL: readahead.c on the PC, address and thread sanitizers. test.sh DIR_OF_readahead.c
P="/mnt/g/Crazy Taxi 3"; H="$(cd "$(dirname "$0")" && pwd)"; D=${1:-$H/../../src/dc/viewer}; W=${WORK:-~/dc/load}/t; mkdir -p $W; cd $W; I="${IMAGE:-$P/build/disc/gdi/track03.iso}"
set -o pipefail; bad=0
head -c 163840000 "$I" > i.iso
for s in address,undefined thread; do gcc -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=$s -I"$H/pc" -I"$D" "$H/readahead_test.c" "$D/readahead.c" -o t_$s -lpthread || exit 1; done
DECODE=1 setarch -R ./t_address,undefined i.iso || bad=1
for s in address,undefined thread; do CLAIM=1 setarch -R timeout 60 ./t_$s i.iso | tail -1; [ ${PIPESTATUS[0]} = 0 ] || bad=1; done
for s in address,undefined thread; do FAST=1 setarch -R timeout 200 ./t_$s i.iso 1 6000 | tail -2; [ ${PIPESTATUS[0]} = 0 ] || bad=1; done
for f in "" 1; do BADTAB=1 ${f:+env FAST=1} setarch -R timeout 200 ./t_address,undefined i.iso 1 6000 | tail -2; [ ${PIPESTATUS[0]} = 0 ] || bad=1; done
# the loads of the measuring run, each command of 1-F fails once; then places that never can be read
for s in address,undefined thread; do SEQ=1 setarch -R timeout 200 ./t_$s "$I" 1 9000 > seq_$s.txt; [ $? = 0 ] || bad=1; tail -${S:-1} seq_$s.txt; done
for s in address,undefined thread; do for f in "" 1; do for k in 4 5; do BADSPOT=1 ${f:+env FAST=1} setarch -R timeout 200 ./t_$s i.iso $k 6000 | tail -1; [ ${PIPESTATUS[0]} = 0 ] || bad=1; done; done; done
# all twelve side by side, ${JOBS:-6} at a time: they mostly sleep
export T; for s in address,undefined thread; do for k in 1 2 3; do for m in 6000 1000; do echo "$s $k $m"; done; done; done | xargs -P ${JOBS:-6} -L 1 bash -c 'o=r_$0_$1_$2.txt; timeout 300 setarch -R ./t_$0 i.iso $1 $2 > $o 2>&1; e=$?; (echo "== $0 seed $1 limit $2: exit $e"; tail -${T:-2} $o); [ $e = 0 ]' || bad=1
# below cdrom_*: KallistiOS's cdrom.c with gdrom.c and disc.c, the drive fails in the middle of a command
WORK=$W bash "$H/bios/build.sh" "$D" || bad=1
echo "failed: $bad"; exit $bad
