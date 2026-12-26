#!/bin/bash
# tools/regress/autosave.sh [SRC_DIR]   the automatic save after a round, on every way out of it, in the game's own menus and screens on the PC: the power goes off at a chosen moment, and what is on the card is read
#   with other means (autosave.c). The card is made as slow as a real one (docs/OPTIONS.md: about 2.3 s until the record is safe). Cases and what is expected: autosave.py. About half a minute.
#   exit 0 = as expected, 1 = not, 3 = could not run      DATA=~/dc/regress/refdata   JOBS=4   NAME=autosave
{
if ! grep -qi microsoft /proc/version 2>/dev/null || [ -n "$MSYSTEM" ]; then
  export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'; w() { local q="$(cygpath -am "$1")"; echo "/mnt/$(echo ${q:0:1} | tr A-Z a-z)${q:2}"; }
  D="$(cd "$(dirname "$0")" && pwd)"; exec wsl -d Ubuntu-24.04 -- env "JOBS=$JOBS" "DATA=$DATA" "NAME=$NAME" "ONLY=$ONLY" bash "$(w "$D")/$(basename "$0")" ${1:+"$(w "$1")"}; fi
R="$(dirname "$(readlink -f "$0")")"; P="$(readlink -f "$R/../..")"; S="${1:-$P/src}"; B=~/dc/regress; [ "$NAME" = "$(hostname)" ] && NAME=; W=$B/${NAME:-autosave}; D=${DATA:-$B/data}; export JOBS=${JOBS:-4} NODC=1
[ -d "$S/dc/viewer" ] || { echo "no sources in $S"; exit 3; }; [ -f $D/menu.pak ] || { echo "no data in $D"; exit 3; }
mkdir -p $W/src; rsync -rtc --delete --exclude '*.orig' "$S/" $W/src/; bash "$R/build.sh" $W; [ -x $W/vh ] || { grep -m5 "error\|undefined" $W/host.log; exit 3; }
gcc -O1 -w -I$W/src/reference -I$W/src/host "$R/autosave.c" $W/src/reference/save_ref.c -o $W/cardread || exit 3
rm -rf $W/out; mkdir -p $W/out; python3 -I "$R/autosave.py" $W/vh $D $W/out $W/cardread; exit $?
}
