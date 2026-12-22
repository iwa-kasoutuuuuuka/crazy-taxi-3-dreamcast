#!/bin/bash
# respawn test of drive.c on the PC, 3 cities in parallel
P="/mnt/g/Crazy Taxi 3"; mkdir -p ~/dc/hostview; cd ~/dc/hostview
gcc -O2 -g -w -std=gnu11 -fsanitize=address,undefined -DCT3_COL2 -I"$P/src/dc" -I"$P/src/reference" "$P"/src/dc/viewer/{drive,drive_test}.c "$P/src/reference/"{replay_ref,crazyx_cars,peds_ref,props_ref}.c -o dt -lm || exit 1
export ASAN_OPTIONS=detect_leaks=0
for c in ac lv sa; do timeout 60 ./dt "$P/build/data/$c.cl2" "$P/build/data/$c.wal" 2>&1 | head -12 & done; wait
