#!/bin/bash
# sweep.sh BUILD TAG DATA PLACES_DIR "NAME[:views] ..." [vh args]   GPU times of every place -> ~/dc/gpusweep/o/TAG/NAME.csv ; JOBS=4   PART=2000 views a job   LEN="len=20 eval=10,19" with hop=12
W=~/dc/gpusweep; cd $W; export B=$1 T=$2 D=$3 PL="$4" PART=${PART:-2000}; L=$5; shift 5; export X="$*"; mkdir -p o/$T
declare -A S=([ac]=ac [lv]=lv [sa]=sa); k=0; for s in x1f x1i x1j x1l x2b x2d x2e x2g x2h x2i x2j x1a x1b x1c x1d x1e x1g x1h x1k x2a x2c x2f; do S[$s]=x$(echo 0123456789abcdefghijkl | cut -c$((k+1))); k=$((k+1)); done
one() { n=$1 a=$2 b=$3 s=$4; o=o/$T/$n.$a; mkdir -p $o; timeout 7200 nice ./$B/vh $D $o - start=$s fps=60 frames=100000000 places="$PL/$n.bin" from=$a to=$b ${LEN:-len=18 eval=16} $X > $o/log 2>&1; e=$?; [ $e = 0 ] || echo "$n $a exit $e: $(grep -a 'CHECK\|NOMEM\|HANG' $o/log | head -2)"; rm -f $o/trace.txt $o/steps.txt $o/events.txt; }; export -f one
for q in $L; do n=${q%:*}; m=${q#*:}; c=$(( $(stat -Lc %s "$PL/$n.bin") / 20 )); [ $m != $q ] && [ $m -lt $c ] && c=$m; for((a = 0; a < c; a += PART)); do b=$((a + PART)); echo $n $a $((b < c ? b : c)) ${S[${n%%_*}]}; done; done | xargs -P ${JOBS:-4} -L1 bash -c 'one $0 $1 $2 $3'
for q in $L; do n=${q%:*}; { head -1 o/$T/$n.0/gpu.csv; for f in $(ls -d o/$T/$n.*/ | sort -t. -k2n); do tail -n +2 $f/gpu.csv; done; } > o/$T/$n.csv; echo "$n $(($(wc -l < o/$T/$n.csv) - 1)) places"; done
