#!/bin/bash
# tools/regress/again/build.sh [SRC_DIR]   WSL. Builds ~/dc/again/NAME/vh for run.sh: the PC program of the regression check with the words of again.h. O=NAME (default "live")
A="$(readlink -f "$(dirname "$0")")"; P="$(readlink -f "$A/../../..")"; S="$(readlink -f "${1:-$P/src}")"; W=~/dc/again/${O:-live}; rm -rf $W/src; mkdir -p $W/src; cp -r "$S/dc" "$S/reference" "$S/host" $W/src/ || exit 1
V=$W/src/dc/viewer/viewer.c; [ $(grep -c '(uint32_t)(now \* 3 / 50000)' $V) = 1 ] || { echo "viewer.c: the clock of the picture is not where it was"; exit 1; }
sed -i 's/(uint32_t)(now \* 3 \/ 50000)/host_t60()/; 0,/^#include/s//unsigned host_t60(void);\n#include/' $V; mkdir -p $W/src/dc; cp "$A/again.h" $W/src/dc/
rm -f $W/vh; NODC=1 XD=-DAGAIN bash "$P/tools/regress/build.sh" $W; [ -x $W/vh ] && python3 "$A/syms.py" $W && echo built $W/vh || { grep -E "error|undefined|FAILED" $W/host.log | head -30; exit 1; }
