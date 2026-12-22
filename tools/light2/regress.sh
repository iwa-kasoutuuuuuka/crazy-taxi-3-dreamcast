#!/bin/bash
# WSL: 新旧を同じ検査機で走らせる。usage: regress.sh base|new|both [RUNS]   データは ~/dc/work_look/data_{base,new,both}。both = new + 描く物の一覧(.zon)
P="$(readlink -f "$(dirname "$(readlink -f "$0")")/../..")"; D=~/dc/work_look/data_$1; W="$P/build/work_look2"
if [ "$1" = base ]; then S="$W/snap/src"; bash "$P/tools/regress/data.sh" ~/dc/work_look/data_base || exit 1
else mkdir -p $D; rsync -rt --delete ~/dc/work_look/data_base/ $D/; N="$W/tree/build/data"; cp "$N"/pass/*.pak "$N"/v2/trafcar.pak "$N"/vq/{peds.pak,ac.prp,lv.prp,sa.prp,car??.pak,d??.pak} $D/; [ -n "$CITY" ] && cp "$W"/out/*.{pak,sky} $D/
[ $1 = both ] && :; [ -n "$SRC" -o $1 = both ] && cp "$P"/build/work_fast/round2/zon/*.zon $D/; S="$W/${SRC:-$1}/src"; fi
NAME=look_${SRC:-$1} KEEP=1 JOBS=3 DATA=$D RUNS="$2" bash "$P/tools/regress_look/run.sh" "$S"
