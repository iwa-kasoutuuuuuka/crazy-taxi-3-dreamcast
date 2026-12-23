#!/bin/bash
# tools/soak/fault.sh NAME [N]   script "tour" with one trouble a run: disc read errors (Nth read), short and slow reads, missing files, RAM and VRAM refusals. Prints how each run ended, grouped
#   exit 0 = all of the script; 7 = to the end, but the game refused rounds with its notice, went back to the title and answered there (LEFT OUT n, script.h); 1 3 4 5 6 124 = a fault: look at the log ~/dc/soak/fault/NAME.*.log
#   First three hangs made on purpose: if one of them is not reported as a hang the test itself is broken, and it stops
#   ONLY=text  only these troubles    LIMIT=seconds for one run    SCRIPTS=folder of tour.txt    JOBS=4
P="$(readlink -f "$(dirname "$0")/../..")"; export N=$1 P; C=${2:-40}; F=~/dc/soak/fault; mkdir -p $F; rm -f $F/$N.*
# a button pressed while a slow disc still holds up a menu only skips its movement: wait first
sed 's/^log MENU screen.*/&\nwait 1/; s/^press RIGHT$/&\nwait 1/' "${SCRIPTS:-$P/build/work_soak/s}/tour.txt" > $F/$N.script; [ -s $F/$N.script ] || exit 2
export DATA=${DATA:-~/dc/regress/data}; export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000 UBSAN_OPTIONS=print_stacktrace=1
one() { L=~/dc/soak/fault/$N.$(echo "$1" | tr " /" "__").log; O=~/dc/soak/$N/fault/$(echo "$1" | tr " /" "__"); mkdir -p $O; timeout ${LIMIT:-240} ~/dc/soak/$N/vh $DATA $O ~/dc/soak/fault/$N.script ram=14416000 until=40000 $1 > "$L" 2>&1; e=$?
w=$(grep -a -m1 "SUMMARY\|runtime error\|^HANG\|MAIN RET\|^SCRIPT\|^CHECK\|^LEFT OUT" $L | sed 's/\[[0-9.]*\]//;s#/home/[^ ]*/##' | cut -c1-130); echo "$e | $w | $1"; }; export -f one
all() { xargs -r -P ${JOBS:-4} -d '\n' -I{} bash -c 'set -- "{}"; one "$1"'; }
# the title is dead after a refused round; the choice of the driver is dead; the 60th opening of a file never comes back
printf 'missing=ac.pak deaf=2\ntimeout=100 deaf=3\nstall=60\n' | all > $F/$N.control
[ "$(cut -d'|' -f1,3 $F/$N.control | LC_ALL=C sort | tr -d '\n')" = "5 | missing=ac.pak deaf=25 | timeout=100 deaf=36 | stall=60" ] || { echo "the deliberate hangs were not found:"; cat $F/$N.control; exit 2; }
echo "deliberate hangs found: 3 of 3"
{ for i in $(seq 1 $C); do echo "failnth=$((i * 9))"; echo "failmemnth=$((i * 5))"; echo "seed=$i failvram=0.0003"; done; for i in 1 2 3 4 5 6; do echo "seed=$i slow=1.5"; echo "seed=$i shortread=0.01"; echo "seed=$i failread=0.02"; echo "seed=$i jitter=8"; done
for f in $(ls $DATA | grep "^ac\.\|^x1f\|pak$\|mot$\|map$\|rpy$\|^land" | grep -v "^c[0-9]\|car[0-9]\|^d[0-9]\|^x[12][^f]\|^lv\|^sa"); do echo "missing=$f"; done; } | grep -e "${ONLY:-.}" > $F/$N.jobs
all < $F/$N.jobs > $F/$N.sum
sort $F/$N.sum | awk -F' [|] ' '{k=$1" | "$2; n[k]++; if(n[k]<=4) ex[k]=ex[k]" ("$3")"} END{for(k in n) print n[k]" x exit "k" :"ex[k]}' | sort -nr
! grep -qv "^[07] " $F/$N.sum
