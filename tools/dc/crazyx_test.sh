#!/bin/bash
# PC play test (ASan/UBSan) and SH-4 build of the Crazy X code, in WSL: crazyx_test.sh   outputs in ~/dc/work_cx
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_cx; rm -rf $W/src; mkdir -p $W/src $W/data; cd $W/src || exit 1; export ASAN_OPTIONS=detect_leaks=0
cp "$P"/src/dc/*.[ch] "$P"/src/dc/viewer/{drive.c,drive.h,physics_col2.c,hit_gen.c,camera_gen.c} "$P"/src/dc/viewer/hit_gen.h . 2>/dev/null; cp "$P"/src/reference/{game_ref,traffic_ref,peds_ref,props_ref,prp,crazyx_ref,crazyx_rush,crazyx_tab,crazyx_rush_tab,prp_ground}.[ch] . 2>/dev/null; cp "$P"/tools/dc/crazyx_play.c .
cp -u "$P"/build/work_cx/*.{cl2,wal} $W/data/
python3 - <<'PY' || exit 1        # the three changes drive.c needs for the cars of 1-F (docs/CRAZYX.md)
s = open("drive.c", encoding="utf-8").read()
for a, b in (('#include "traffic_ref.h"', '#include "crazyx_rush.h"'),
             ("tfSpawn(&traf, p3, v3, C.rot[1]);", "if (haveTraf == 2) rushSpawn(&traf, p3, C.rot[1]); else tfSpawn(&traf, p3, v3, C.rot[1]);"),
             ("tfMove(&traf); LAP", "if (haveTraf == 2) { float p3[3], v3[3]; memcpy(p3, &C.pos, 12); memcpy(v3, &C.vel, 12); rushMove(&traf, p3, v3, C.state != 0 && C.state != 3); } else tfMove(&traf); LAP"),
             ("static void place(Vec3 p, int32_t yaw) {", "int drive_rush(uint32_t seed) { memset(passState, 0, sizeof passState); passed = 0; return haveTraf = rushInit(&traf, trafGround, &W, seed) ? 2 : 0; }\nstatic void place(Vec3 p, int32_t yaw) {")):
    assert s.count(a) == 1, a; s = s.replace(a, b)
open("drive.c", "w", encoding="utf-8").write(s)
PY
F="-std=gnu11 -O1 -g -fsanitize=address,undefined -DCT3_COL2 -DCT3_HOST -I."
gcc $F -w -c drive.c peds_ref.c props_ref.c crazyx_rush.c game_ref.c && gcc $F -Wall -Wextra -c crazyx_ref.c crazyx_play.c && gcc -fsanitize=address,undefined *.o -o play -lm || exit 1
for s in x1f x1i x1j x1l x2b x2d x2e x2g x2h x2i x2j; do timeout 100 ./play $W/data $s > $W/$s.log 2>&1 & done; wait; for s in $W/x*.log; do cut -c1-700 $s | head -8; done; rm -f *.o
# the viewer's drawing code on the packs
L=$W/load; rm -rf $L; mkdir -p $L $W/out; cp "$P"/src/dc/*.[ch] "$P"/src/dc/render_opt/{citydraw.c,citydraw.h,ctpack2.h} "$P"/src/host/*.[ch] $L/; cp -r "$P/src/host/dc" $L/; cp "$P"/src/reference/{game_ref,crazyx_ref,crazyx_tab}.[ch] "$P"/tools/dc/crazyx_load.c $L/ 2>/dev/null; cp -u "$P"/build/work_cx/*.{pak,sky} $W/data/; cd $L
echo 'const char *load_city; __attribute__((constructor)) static void f(int c, char **v) { load_city = c > 3 ? v[3] : ""; }' > name.c
gcc -std=gnu11 -O1 -g -w -fsanitize=address,undefined -fno-strict-aliasing -DCT3_COL2 -DCT3_HOST -I. crazyx_load.c name.c citydraw.c scenery.c host.c crazyx_ref.c game_ref.c -o load -lm -lpthread || exit 1
for s in x1f x1i x1j x1l x2b x2d x2e x2g x2h x2i x2j; do timeout 60 ./load $W/data $W/out $s 24 1000 > $W/$s.load 2>&1 & done; wait; for s in $W/x*.load; do echo "$(basename $s .load) $(head -c 900 $s | tr '\n' ' ')"; done; cd $W/src
. ~/dc/kos/environ.sh; for f in crazyx_ref crazyx_rush; do kos-cc -O2 -Wall -Wextra -std=gnu11 -c $f.c -o $f.o && sh-elf-size $f.o | tail -1; done
