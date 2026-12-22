#!/bin/bash
# リプレイ部品: PC試験(ASan/UBSan)と Dreamcast のコンパイル。作業場所は ~/dc/work_replay
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_replay; mkdir -p $W; cd $W || exit 1; export ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1
( gcc -O2 -g -w -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DCT3_COL2 -DCT3_HOST -I"$P/src/dc" -I"$P/src/reference" -I"$P/src/dc/viewer" "$P/tools/replay_test.c" "$P/src/reference/"{replay,traffic,peds,props}_ref.c -o rt -lm ) & a=$!
( gcc -O3 -ffast-math -w -std=gnu11 -DCT3_COL2 -DCT3_HOST -I"$P/src/dc" -I"$P/src/reference" -I"$P/src/dc/viewer" "$P/tools/replay_test.c" "$P/src/reference/"{replay,traffic,peds,props}_ref.c -o rtfast -lm ) & b=$!
wait $a || exit 1; wait $b || exit 1
B="$P/build/data"; O="$P/build/work_replay"
( . ~/dc/kos/environ.sh; kos-cc -O3 -ffast-math -Wall -Wextra -std=gnu11 -DCT3_COL2 -I"$P/src/reference" -c "$P/src/reference/replay_ref.c" -o replay_ref.o && ~/dc/sh-elf/bin/sh-elf-size replay_ref.o && ~/dc/sh-elf/bin/sh-elf-nm -u replay_ref.o | tr '\n' ' '; echo
  printf '#include "../src/dc/viewer/drive.c"\n#include "replay_glue.h"\nchar szPlay[sizeof(RpyPlay)], szRec[sizeof(RpyRec)], szCam[sizeof(RpyCam)], szCar[sizeof(RpyCar)];\n' > glue.c; sed -i "s|../src|$P/src|" glue.c
  kos-cc -O3 -ffast-math -Wall -Wextra -std=gnu11 -DCT3_COL2 -I"$P/src/dc" -I"$P/src/reference" -I"$P/src/dc/viewer" -c glue.c -o glue.o 2> glue.log; grep -A3 replay_ glue.log; grep -c warning glue.log; ~/dc/sh-elf/bin/sh-elf-nm -S glue.o | grep ' _sz' ) > kos.txt 2>&1 &
i=0; for f in "$O"/*.rpy; do n=$(basename "$f" .rpy); c=$(echo ${n:4:2} | tr A-Z a-z); timeout 300 ./rt road "$B/$c.cl2" "$B/$c.wal" "$f" "$n.ppm" > "road_$n.txt" 2>&1 & done
for c in ac lv sa; do for s in 1 2; do timeout 300 ./rt drive "$B/$c.cl2" "$B/$c.wal" $s > drive_$c$s.txt 2>&1 & done; timeout 300 ./rtfast drive "$B/$c.cl2" "$B/$c.wal" 3 > drive_fast_$c.txt 2>&1 & done
for c in ac lv sa; do timeout 300 ./rt traffic "$B/$c.cl2" "$B/$c.wal" "$B/$c.trf" > traffic_$c.txt 2>&1 & done
for n in ADV_AC END_LV_2; do timeout 300 ./rt bad "$O/$n.rpy" > bad_$n.txt 2>&1 & done; timeout 300 ./rtfast bad "$O/ADV_SA.rpy" > bad_fast.txt 2>&1 &
wait; cat road_*.txt drive_*.txt traffic_*.txt bad_*.txt kos.txt
