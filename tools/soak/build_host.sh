#!/bin/bash
# tools/soak/build_host.sh [SRC_DIR]   builds ~/dc/soak/NAME/vh; O=NAME (default "live"); PATCHES="a.diff b.diff" applied to the copy (-p1 below src/)
# The PC machine is the one of tools/regress (host.c with -DSOAK), so new calls of the game need no second stand-in.
P="$(readlink -f "$(dirname "$0")/../..")"; S="$(readlink -f "${1:-$P/src}")"; W=~/dc/soak/${O:-live}; rm -rf $W/src; mkdir -p $W/src; cp -r "$S/dc" "$S/reference" $W/src/ && cp -r "$P/src/host" $W/src/ || exit 1
cd $W/src || exit 1; for p in $PATCHES; do patch -p1 --no-backup-if-mismatch < "$p" || exit 1; done
rm -f $W/vh; NODC=1 HOOK="$P/tools/soak/hook.py" XD=-DSOAK bash "$P/tools/regress/build.sh" $W; [ -x $W/vh ] && echo built $W/vh || { grep -E "error|undefined|FAILED|Assert" $W/host.log | head -30; exit 1; }
