#!/bin/bash
# old and new drawing on the PC with the same cameras (24 per city) -> build/work_render/host_{old,new}/*.ta + .vram ; logs in ~/dc/work_render/host
# usage: host_test.sh [BASE]   BASE = folder with src/dc and src/host (default: the project). Then: compare.py
P="/mnt/g/Crazy Taxi 3"; B="${1:-$P}"; R="$P/src/dc/render_opt"; O="$P/build/work_render"; W=~/dc/work_render/host; mkdir -p $W/d1 $W/d2 "$O"/host_{old,new}; cd $W; export ASAN_OPTIONS=detect_leaks=0; rm -f *.log
python3 "$R/patch_viewer.py" "$B/src/dc/viewer/viewer.c" old.c --old --bench && python3 "$R/patch_viewer.py" "$B/src/dc/viewer/viewer.c" new.c --bench || exit 1
F="-O2 -g -std=gnu11 -w -fsanitize=address,undefined -DCT3_COL2 -DCT3_HOST -DBENCH_FRAMES=2 -I$W/inc"; rm -rf inc; mkdir inc; cp "$B"/src/dc/*.[ch] "$B"/src/dc/viewer/* "$B"/src/host/*.h "$R"/*.h inc/; cp -r "$B/src/host/dc" inc/; rm inc/viewer.c
sed -i -E 's/(define CAP_(OP|PT|TR|HARD) +)[0-9]+/\1200000/' old.c                 # reference pictures: nothing may be dropped
sed -i -E 's/(define RAM_BUDGET +).*/\1(64 << 20)/' old.c new.c      # same resident chunks on both sides
for v in old new; do gcc $F -Dmain=viewer_main -c $v.c -o $v.o || exit 1; done
gcc $F -c inc/drive.c -o r.o && gcc $F -c inc/chars.c -o c.o && gcc $F -Wall -c "$R/citydraw.c" -o cd.o && sed 's/^#define READ_SEEK.*/#define READ_SEEK 0.0001/' "$B/src/host/host.c" > host.c && gcc $F -c host.c -o h.o || exit 1
gcc -fsanitize=address,undefined old.o r.o c.o h.o -o vold -lm -lpthread && gcc -fsanitize=address,undefined new.o cd.o r.o c.o h.o -o vnew -lm -lpthread || exit 1
cp -u "$P"/build/data/{ac,lv,sa}.{pak,cam,cl2} "$P"/build/data/car.pak "$P"/build/data/chars/{chars.map,lite.mot,d00.pak} d1/; cp -u d1/*.{cam,cl2,map,mot} d1/d00.pak d2/; cp "$O"/{ac,lv,sa,car}.pak d2/
for v in old new; do [ $v = old ] && d=d1 || d=d2; for c in ac lv sa; do timeout 100 ./v$v $d "$O/host_$v" $c 48 2 > $v.$c.log 2>&1 & done; wait; done
grep -H "HOST\|rror\|BAD" *.log; for c in ac lv sa; do echo "== $c"; paste -d' ' <(grep BENCH $W/old.$c.log | cut -d' ' -f3,6-) <(grep BENCH $W/new.$c.log | cut -d' ' -f6-); done
