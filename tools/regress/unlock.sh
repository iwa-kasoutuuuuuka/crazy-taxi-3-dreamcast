#!/bin/bash
# tools/regress/unlock.sh [SRC_DIR]   the way from an empty memory card to everything open, with the conditions of the original (CT3_UNLOCK_ALL 0): the game's own menus, results, notices and save,
#   one stage after the other, every time a new start of the program that reads the card. The results come from the harness (clear=, earn= in host/host.c). About half a minute. unlock.py says what is expected
#   exit 0 = as expected, 1 = not, 3 = could not run
{
if ! grep -qi microsoft /proc/version 2>/dev/null || [ -n "$MSYSTEM" ]; then
  export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'; w() { local q="$(cygpath -am "$1")"; echo "/mnt/$(echo ${q:0:1} | tr A-Z a-z)${q:2}"; }
  D="$(cd "$(dirname "$0")" && pwd)"; exec wsl -d Ubuntu-24.04 -- env "JOBS=$JOBS" "XD=$XD" bash "$(w "$D")/$(basename "$0")" ${1:+"$(w "$1")"}; fi
R="$(dirname "$(readlink -f "$0")")"; P="$(readlink -f "$R/../..")"; S="${1:-$P/src}"; B=~/dc/regress; W=$B/unlock; export JOBS=${JOBS:-4} NODC=1 XD="${XD:--DCT3_UNLOCK_ALL=0}"
[ -d "$S/dc/viewer" ] || { echo "no sources in $S"; exit 3; }
[ -f $B/data/menu.pak ] || { echo "no data: run.sh first"; exit 3; }
mkdir -p $W/src; exec 9> $B/lock; flock -n 9 || { echo "another check is running, waiting"; flock 9; }
rsync -rtc --delete --exclude '*.orig' "$S/" $W/src/; bash "$R/build.sh" $W; [ -x $W/vh ] || { grep -m5 "error\|undefined" $W/host.log; exit 3; }
rm -rf $W/out; mkdir -p $W/out; python3 -I "$R/unlock.py" $W/vh $B/data $W/out; exit $?
}
