#!/bin/bash
# tools/clear/replay.sh VH [DATA_DIR] [OUT_DIR]   plays the recorded drives of runs/ in the PC program of tools/regress/build.sh: every stage has to end in "cleared". docs/CRAZYX2.md 11
#   ONLY="x7 xl" only these    JOBS=4
{
R="$(dirname "$(readlink -f "$0")")"; V="$(readlink -f "$1")"; export V D="${2:-$HOME/dc/regress/data}" O="${3:-$HOME/dc/clear_out}" R; [ -x "$V" ] || { echo "no program $V"; exit 3; }; mkdir -p "$O"
one() { x=$1; f="$R/runs/$x.txt"; o="$O/$x"; mkdir -p "$o"; n=$(tail -1 "$f" | cut -d' ' -f1)
  export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0 UBSAN_OPTIONS=print_stacktrace=1
  timeout 3000 "$V" "$D" "$o" - start=$x fps=60 "stepinput=$f" steps=$((n + 700)) > "$o/log.txt" 2>&1; e=$?
  grep -aq "STAGE state [0-9]* -> 3\|STAGE state 3" "$o/log.txt" && s=cleared || s="NOT CLEARED"; [ $e = 0 ] && ! grep -aq "runtime error\|AddressSanitizer" "$o/log.txt" || s="$s, exit $e"
  echo "$x $s"; [ "$s" = cleared ]; }; export -f one
for f in "$R"/runs/x?.txt; do x=$(basename "$f" .txt); [ -z "$ONLY" ] || case " $ONLY " in *" $x "*) ;; *) continue;; esac; echo $x; done | xargs -P ${JOBS:-4} -I{} bash -c 'one {}' > "$O/result.txt"; e=$?; sort "$O/result.txt"; exit $(( e != 0 ))
}
