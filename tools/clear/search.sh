#!/bin/bash
# tools/clear/search.sh xK OUT_FILE [NAME=VALUE...]   WSL. Looks for a drive that clears a stage (build.sh first; the settings are read in cs_main() of search.c). docs/CRAZYX2.md 11
#   CS_BIN=~/dc/clear/cs    DATA=~/dc/regress/data    CS_COL=folder with the .col and .wal of all stages (default: gathered from build/)    e.g. search.sh x4 /tmp/x4.txt SEED=3 LIMIT=60 REV=10
P="$(readlink -f "$(dirname "$0")/../..")"; x=$1; export CS_OUT="$(readlink -f "$2")" D="${DATA:-$HOME/dc/regress/data}"; shift 2; for a in "$@"; do export "${a?}"; done
export MALLOC_MMAP_THRESHOLD_=1000000000 MALLOC_MMAP_MAX_=0          # everything in the heap: a block of its own would not be saved and put back with the rest
T=$(mktemp -d); cd $T || exit 1; [ -n "$CS_COL" ] || { cp "$P"/build/work_cx/*.col "$P"/build/work_cx2/out/*.col "$P"/build/data/{ac,lv,sa}.col "$D"/*.wal . 2>/dev/null; export CS_COL=$T; }
"${CS_BIN:-$HOME/dc/clear/cs}" "$D" . - start=$x fps=60 ram=16000000 | grep -a "^CLEAR\|^NOT\|cleared\|^shots\|^lev\|^stuck\|^PLAY\|^step\|^pin\|FAULT\|^M "; e=${PIPESTATUS[0]}; cd /; rm -rf $T; exit $e
