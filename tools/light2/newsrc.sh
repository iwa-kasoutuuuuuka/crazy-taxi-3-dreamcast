#!/bin/bash
# Git Bash: snap/src -> new/src と both/src (写しに変更を入れる)。light.c .h light_ref.h の原本は build/work_look2/keep。both = 担当 a6d7 の「描く物の一覧」(zones_agent.diff, zones.c/h, fastmath.c)も入れた物
cd "$(dirname "$0")/../../build/work_look2" || exit 1; PY="${PY:-python}"; Z=../work_fast/round2/q3/src/dc/viewer
one() { cp keep/light.[ch] $1/src/dc/; cp keep/light_ref.h $1/src/reference/; "$PY" ../../tools/light2/patch_src.py $1/src; }
rm -rf new/src both/src; mkdir -p new both; cp -r snap/src new/; one new
cp -r snap/src both/; (cd both; patch -s -p1 < ../zones_agent.diff > /dev/null); cp $Z/{zones.c,zones.h,fastmath.c} both/src/dc/viewer/
M=both/src/dc/viewer/Makefile; rm -f $M.rej; find both -name "*.orig" -delete; sed -i 's/^OBJS = viewer.o /OBJS = viewer.o fastmath.o /' $M; one both; find both -name "*.rej"
