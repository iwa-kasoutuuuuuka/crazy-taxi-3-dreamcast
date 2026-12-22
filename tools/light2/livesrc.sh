#!/bin/bash
# Git Bash: 今の src に、描く物の一覧(まだ入っていなければ)と明かりの変更を入れた写しを build/work_look2/livetest に作る。確かめ: SRC=livetest CITY=1 regress.sh both
cd "$(dirname "$0")/../../build/work_look2" || exit 1; PY="${PY:-python}"; Z=../work_fast/round2/q3/src/dc/viewer; D=livetest/src/dc; M=$D/viewer/Makefile; rm -rf ./livetest; mkdir livetest; cp -r ../../src livetest/
if [ ! -e $D/viewer/zones.c ]; then (cd livetest; patch -s -p1 < ../zones_agent.diff > /dev/null); cp $Z/{zones.c,zones.h,fastmath.c} $D/viewer/; rm -f $M.rej; grep -q '^OBJS.*fastmath' $M || sed -i 's/^OBJS = viewer.o /OBJS = viewer.o fastmath.o /' $M; fi
find livetest -name "*.orig" -delete; cp keep/light.[ch] $D/; cp keep/light_ref.h livetest/src/reference/; "$PY" ../../tools/light2/patch_src.py livetest/src; find livetest -name "*.rej"
