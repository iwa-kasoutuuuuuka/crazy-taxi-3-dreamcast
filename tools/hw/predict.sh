#!/bin/bash
# predict.sh VIEWER.ELF DATA_DIR OUT_DIR   (WSL) the measuring run of diag.c in the model of the console: OUT_DIR/measure.log, about 20 minutes. DATA_DIR = the files of the disc. Then, on Windows:
#   python tools/dc/measure.py predict OUT_DIR/measure.log      writes the predictions into src/dc/measure_data.h. Again after every change of speed, drawing or data, and before a disc is handed out
set -e; S="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$3"; gcc -O3 -march=native -w "$S/sh4sim.c" "$S/pvrmodel.c" -o "$3/sh4sim" -lm
timeout 5400 "$3/sh4sim" "$1" "$2" "$3/measure" "start=--!mx-" frames=14000 hz=60 gpu=1 seek=0.004 rate=3e6 > "$3/measure.out" 2>&1 || true
grep -a "MEAS spot" "$3/measure.log" | tail -30; [ "$(grep -ac 'MEAS spot' "$3/measure.log")" = "$(grep -a -m1 'define M_SPOTS' "$S/../../src/dc/measure_data.h" | tr -dc 0-9)" ] || { echo "NOT COMPLETE"; tail -3 "$3/measure.out"; exit 1; }
