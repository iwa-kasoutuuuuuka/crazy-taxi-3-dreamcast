#!/bin/bash
# window.c を PC で動かす (ASan/UBSan)。描画列は build/work_end2/test/ へ。続けて Windows で: python tools/dc/window_test.py [--png]
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_end2/host; rm -rf $W; mkdir -p $W/out $W/data; cd $W; cp "$P"/build/work_end2/out/*.pak data/
sed 's/#define PVR_SET(r, v) ((void)(v))/void host_set(uint32_t, uint32_t);\n#define PVR_SET(r, v) host_set(r, v)/' "$P/src/host/kos.h" > kos.h
gcc -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -fsanitize=address,undefined -fno-sanitize-recover=undefined -I. -I"$P/src/dc" -I"$P/src/reference" "$P/src/dc/window.c" "$P/src/reference/save_ref.c" "$P/tools/dc/ui_host.c" "$P/tools/dc/window_test.c" -o t -lm 2>&1 | head -60
[ -f t ] && timeout 300 ./t > log.txt 2>&1; echo "exit $?" >> log.txt; cat log.txt | head -40
mkdir -p "$P/build/work_end2/test"; rm -f "$P"/build/work_end2/test/*; cp log.txt out/* "$P/build/work_end2/test/"
