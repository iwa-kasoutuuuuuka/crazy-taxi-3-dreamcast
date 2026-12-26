#!/bin/bash
# tools/regress/run.sh [SRC_DIR]      is this state as good as the last accepted one? docs/REGRESS.md. From Git Bash or WSL.
#   exit 0 = the same, 1 = something changed (look, then accept.sh), 2 = fault, 3 = could not run
#   RUNS="ac menus x" only these (x = all Crazy X stages)    JOBS=4    NODC=1 without the Dreamcast compiler    KEEP=1 all pictures to build/regress/pics    TOL=150 tolerated pixels    DATA=~/dc/regress/refdata the data files of the reference (WSL path)
{   # read as a whole before it starts: the file may be replaced while it runs
if ! grep -qi microsoft /proc/version 2>/dev/null || [ -n "$MSYSTEM" ]; then
  export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'; w() { local q="$(cygpath -am "$1")"; echo "/mnt/$(echo ${q:0:1} | tr A-Z a-z)${q:2}"; }
  D="$(cd "$(dirname "$0")" && pwd)"; exec wsl -d Ubuntu-24.04 -- env "RUNS=$RUNS" "JOBS=$JOBS" "NODC=$NODC" "KEEP=$KEEP" "TOL=$TOL" "NAME=$NAME" "DATA=$DATA" bash "$(w "$D")/$(basename "$0")" ${1:+"$(w "$1")"}; fi
R="$(dirname "$(readlink -f "$0")")"; P="$(readlink -f "$R/../..")"; S="${1:-$P/src}"; export JOBS=${JOBS:-4} R P; T0=$SECONDS
[ -d "$S/dc/viewer" ] || { echo "no sources in $S"; exit 3; }
[ "$NAME" = "$(hostname)" ] && NAME=                                       # WSL itself sets NAME to the name of the machine
if [ -z "$NAME" ]; then [ "$(readlink -f "$S")" = "$P/src" ] && NAME=live || NAME=other; fi
B=~/dc/regress; export W=$B/$NAME D=${DATA:-$B/data}; mkdir -p $W "$P/build/regress"; exec 9> $B/lock; flock -n 9 || { echo "another check is running, waiting"; flock 9; }
rm -rf $W/out $W/state; mkdir -p $W/out; O="$P/build/regress/$([ $NAME = live ] && echo last || echo $NAME)"; rm -rf "$O"; mkdir -p "$O"
# a copy that is one moment of the tree: copy again until nothing changed in between
date '+%F %T' > $W/when; mkdir -p $W/src
for i in 1 2 3 4 5 6; do rsync -rtc --delete --exclude '*.orig' --out-format=%n "$S/" $W/src/ > $W/rsync.log 2>&1 && [ $i -gt 1 ] && [ ! -s $W/rsync.log ] && break; [ $i = 1 ] || sleep 2; done
[ -n "$DATA" ] && : > $W/data.log || bash "$R/data.sh" $D > $W/data.log 2>&1 || { cat $W/data.log; exit 3; }
( cd $D && md5sum * ) > $W/data.md5
T1=$SECONDS; bash "$R/build.sh" $W > $W/build.log; [ -x $B/pics ] && [ $B/pics -nt "$R/pics.c" ] || gcc -O2 -o $B/pics "$R/pics.c" || exit 3
T2=$SECONDS
one() { IFS='|' read -r n s a <<< "$1"; n=${n// }; s=${s// }; o=$W/out/$n; mkdir -p $o; [ "$s" = - ] || s="$R/scripts/$s"
  export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000 UBSAN_OPTIONS=print_stacktrace=1
  timeout ${LIMIT:-90} $W/vh $D $o "$s" $a > $o/log.txt 2>&1; echo $? > $o/code
  case $n in x0?) m=$(sed -n 's/.*CT3DC: \([0-9a-z]*\) loaded.*/\1/p' $o/log.txt | head -1); m=x${m#x}; [ $m != x ] && [ ! -e $W/out/$m ] && mv $o $W/out/$m;; esac; }; export -f one
if [ -x $W/vh ]; then
  q=$(sed -n 's/^#define CX_STAGES *\([0-9]*\).*/\1/p' $W/src/reference/crazyx_ref.h); X=$(echo 0 1 2 3 4 5 6 7 8 9 a b c d e f g h i j k l m n o p q r s t u v w x y z | cut -d' ' -f1-${q:-$(ls $D/x??.pak | wc -l)})
  while IFS= read -r l; do case $l in '#'*|'') ;; 'x |'*) for k in $X; do echo "x0$k | - | start=x$k${l##*|}"; done;; *) echo "$l";; esac; done < "$R/runs.txt" > $W/list.all
  if [ -n "$RUNS" ]; then for r in $RUNS; do [ $r = x ] && r='x0.'; grep "^$r |" $W/list.all; done > $W/list; else cp $W/list.all $W/list; fi
  xargs -r -P $JOBS -d '\n' -I{} bash -c 'one "$1"' _ {} < $W/list
fi
T3=$SECONDS; find $B/cache -type f -mtime +4 -delete; rsync -rtcn --delete --exclude '*.orig' --out-format=%n "$S/" $W/src/ 2>/dev/null | grep -v '/$' > $W/moved
python3 -I "$R/compare.py" "$W" "$P/build/regress/ref" "$O" "$B/pics" "copy $((T1-T0)) build $((T2-T1)) runs $((T3-T2))" $T0 $SECONDS; e=$?
[ -n "$RUNS" ] || echo $e > $W/state; exit $e
}
