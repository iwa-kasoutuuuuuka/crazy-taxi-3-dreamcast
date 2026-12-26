#!/bin/bash
# tools/regress/save_test.sh [SRC_DIR]   the memory card is full, missing, taken out, changed, damaged or of another version, at every moment of a save (save_test.c). A few seconds. exit 0 = OK
if ! grep -qi microsoft /proc/version 2>/dev/null || [ -n "$MSYSTEM" ]; then
  export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'; w() { local q="$(cygpath -am "$1")"; echo "/mnt/$(echo ${q:0:1} | tr A-Z a-z)${q:2}"; }
  D="$(cd "$(dirname "$0")" && pwd)"; exec wsl -d Ubuntu-24.04 -- bash "$(w "$D")/$(basename "$0")" ${1:+"$(w "$1")"}; fi
R="$(dirname "$(readlink -f "$0")")"; S="$(readlink -f "${1:-$R/../../src}")"; W=~/dc/regress/save_test; rm -rf $W; mkdir -p $W; cd $W || exit 3
cp "$S"/dc/*.h "$S"/reference/*.h "$S"/dc/progress.c "$S"/dc/save.c "$S"/dc/options.c "$S"/reference/save_ref.c "$S"/reference/game_ref.c "$S"/host/fakevmu.c "$R/save_test.c" .
gcc -O1 -g -std=gnu11 -w -DCT3_HOST $XD -fsanitize=address,undefined -I. -I"$S/host" *.c -Wl,--unresolved-symbols=ignore-all -Wl,--wrap=vmufs_read,--wrap=vmufs_free_blocks,--wrap=vmufs_write -o t -lm -lpthread || exit 3
ASAN_OPTIONS=detect_leaks=0 timeout 300 ./t
