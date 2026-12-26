#!/bin/bash
# predict.sh VIEWER.ELF DATA_DIR OUT_DIR   (WSL) the measuring run of diag.c in the model of the console: OUT_DIR/measure.log, about 2.5 minutes: its nine loads side by side (JOBS=9; legs= of sh4sim.c). One
# after the other, as on the console, it took 12 minutes, and the means were the same to 0.07 ms (30 places compared, 2026-12-26). DATA_DIR = the files of the disc. Then, on Windows:
#   python tools/dc/measure.py predict OUT_DIR/measure.log      writes the predictions into src/dc/measure_data.h. Again after every change of speed, drawing or data, and before a disc is handed out
# A program up to the 15th set: LEG_FROM=300
set -e; S="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$3"; gcc -O3 -march=native -w ${LEG_FROM:+-DLEG_FROM=$LEG_FROM} "$S/sh4sim.c" "$S/pvrmodel.c" -o "$3/sh4sim" -lm
export E="$1" D="$2" O="$3"; rm -f "$O"/leg?.log "$O"/leg?.out "$O/measure.log"
seq 0 8 | xargs -P "${JOBS:-9}" -I{} sh -c 'timeout 1500 "$O/sh4sim" "$E" "$D" "$O/leg{}" "start=--!mx-" frames=14000 hz=60 gpu=1 seek=0.004 rate=3e6 legs={} > "$O/leg{}.out" 2>&1 || true'
cat "$O"/leg?.out "$O"/leg?.log | grep -a -o "MEAS spot.*" | sort -u | sort -n -k3 > "$O/measure.log"; cat "$O/measure.log"      # the last load is printed by the program itself
[ "$(cut -d' ' -f3 "$O/measure.log" | sort -u | wc -l) $(wc -l < "$O/measure.log")" = "$(grep -a -m1 'define M_SPOTS' "$S/../../src/dc/measure_data.h" | tr -dc 0-9 | sed 's/.*/& &/')" ] || { echo "NOT COMPLETE"; tail -n 3 "$O"/leg?.out; exit 1; }
