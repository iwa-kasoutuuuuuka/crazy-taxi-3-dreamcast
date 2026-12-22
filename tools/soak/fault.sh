#!/bin/bash
# tools/soak/fault.sh NAME [N]   script "tour" with one trouble a run: disc read errors (Nth read), short and slow reads, missing files, RAM and VRAM refusals. Prints how each run ended, grouped
P="/mnt/g/Crazy Taxi 3"; export N=$1 P; C=${2:-40}; mkdir -p ~/dc/soak/fault; rm -f ~/dc/soak/fault/$N.*
export DATA=${DATA:-~/dc/regress/data}; export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000 UBSAN_OPTIONS=print_stacktrace=1
one() { L=~/dc/soak/fault/$N.$(echo "$1" | tr " /" "__").log; O=~/dc/soak/$N/fault/$(echo "$1" | tr " /" "__"); mkdir -p $O; timeout 120 ~/dc/soak/$N/vh $DATA $O "$P/build/work_soak/s/tour.txt" ram=14416000 until=40000 $1 > "$L" 2>&1; e=$?
w=$(grep -a -m1 "SUMMARY\|runtime error\|^HANG\|MAIN RET\|^SCRIPT\|^CHECK" $L | sed 's/\[[0-9.]*\]//;s#/home/[^ ]*/##' | cut -c1-130); echo "$e | $w | $1"; }; export -f one
{ for i in $(seq 1 $C); do echo "failnth=$((i * 9))"; echo "failmemnth=$((i * 5))"; echo "seed=$i failvram=0.01"; done; for i in 1 2 3 4 5 6; do echo "seed=$i slow=1.5"; echo "seed=$i shortread=0.01"; echo "seed=$i failread=0.02"; echo "seed=$i jitter=8"; done
for f in $(ls $DATA | grep "^ac\.\|^x1f\|pak$\|mot$\|map$\|rpy$\|^land" | grep -v "^c[0-9]\|car[0-9]\|^d[0-9]\|^x[12][^f]\|^lv\|^sa"); do echo "missing=$f"; done; } > /tmp/soak_jobs
xargs -P ${JOBS:-4} -d '\n' -I{} bash -c 'set -- "{}"; one "$1"' < /tmp/soak_jobs > ~/dc/soak/fault/$N.sum
sort ~/dc/soak/fault/$N.sum | awk -F' [|] ' '{k=$1" | "$2; n[k]++; if(n[k]<=4) ex[k]=ex[k]" ("$3")"} END{for(k in n) print n[k]" x exit "k" :"ex[k]}' | sort -nr
