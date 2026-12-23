#!/bin/bash
# ui.c を PC で動かす: 範囲と限界の検査、描画列を build/work_ui/out へ書く (絵にするのは tools/dc/ui_render.py)
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_ui/host; mkdir -p $W/out $W/data; cd $W; cp "$P"/build/data/ui/* data/
sed 's/#define PVR_SET(r, v) ((void)(v))/void host_set(uint32_t, uint32_t);\n#define PVR_SET(r, v) host_set(r, v)/' "$P/src/host/kos.h" > kos.h
gcc -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -fsanitize=address,undefined -I. -I"$P/src/dc" "$P/src/dc/ui.c" "$P/src/dc/tape.c" "$P/tools/dc/ui_host.c" "$P/tools/dc/ui_test.c" -o t -lm 2>&1 | head -40
[ -f t ] && timeout 100 ./t > log.txt 2>&1; echo "exit $?" >> log.txt; cp log.txt out/*.ta "$P/build/work_ui/out/"; rm -f t
