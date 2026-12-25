#!/bin/bash
# tools/regress/again/run.sh [CASE...]   WSL. Is the second round like the first one? RETRY, "Try again?", by the menu, after another city, a stage, a replay, the demonstration;
# replays from their beginning again. Without CASE all 59: city0-2 demo0-2 rep0-2 x0-xo ox0-oxo (make.py). About 15 minutes with JOBS=20.
# O=NAME (default "live"), DATA (default ~/dc/regress/data), JOBS (default 8), SRC=another tree's src. Results and pictures: ~/dc/again/NAME/x/CASE/, read again.py -v there
# Exit 1 = the car, the traffic, the sounds, the display or the rules differ, or a case did not come to its end. Differences of the picture only are listed: what still differs is in docs/REGRESS.md
A="$(readlink -f "$(dirname "$0")")"; P="$(readlink -f "$A/../../..")"; export A O=${O:-live}; export W=~/dc/again/$O DATA=${DATA:-~/dc/regress/data}
[ -f $DATA/ac.ctp ] || [ -d $DATA ] || { echo "no $DATA"; exit 2; }
[ -n "$NOBUILD" ] || bash "$A/build.sh" $SRC || exit 1
S=$W/scripts; export S; rm -rf $S; python3 "$A/make.py" $S "$P/tools/clear/runs" || exit 1; mkdir -p $W/x
[ $# -gt 0 ] || set -- $(cd $S; ls *.pairs | sed 's/.pairs//')
export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000 UBSAN_OPTIONS=print_stacktrace=1
one() {
    o=$W/x/$1; rm -rf $o; mkdir -p $o
    timeout 3000 $W/vh $DATA $o $S/$1.txt fps=60 rate=1e9 seek=0.0005 timeout=120 rshots=$(seq -s, 2 97 3600) syms=$W/syms.txt > $o/log.txt 2>&1; e=$?
    [ $e = 0 ] && ! grep -qaE "^CHECK|ERROR|runtime error" $o/log.txt || echo "FAULT exit $e $(grep -aE '^SCRIPT|^CHECK|ERROR|runtime error' $o/log.txt | head -3)" >> $o/all
    while read a b n; do [ -z "$a" ] || python3 "$A/again.py" $W/syms.txt $o $a $o $b $n | sed "s,$W/x/,,g" >> $o/all; done < $S/$1.pairs
}; export -f one
printf '%s\n' "$@" | xargs -P ${JOBS:-8} -I{} bash -c 'one {}'
for n in "$@"; do cat $W/x/$n/all; done > $W/result.txt
awk '/^FAULT/{print; bad++} /against/{k=$1; o[++m]=k; if(/the same/) same++} /^    /&&!/^    (picture|vertices)/{if(!(k in r)) bad++; r[k]=1; print k, $0} /^    picture/{p[k]++; if($3+0>x[k]) x[k]=$3+0} /^    vertices/{v[k]=$3}
     END{for(i=1;i<=m;i++) if((o[i] in v)||(o[i] in p)) printf "%s: only the picture, vertices in %d, seen in %d of 38, at most %d pixels\n", o[i], v[o[i]], p[o[i]], x[o[i]]; printf "%d comparisons, %d the same to the last pixel, %d with other faults\n", m, same, bad; exit bad>0}' $W/result.txt | cut -c1-240
exit ${PIPESTATUS[0]}
