#!/bin/bash
# usage: cx_sound_test.sh NAME STAGE...   NAME = finished run of sim.sh with stage_sound.c; original stage numbers (1 2 3 4 5 6 7 10 17)
P="/mnt/g/Crazy Taxi 3"; cd ~/dc/audiocheck/$1 || exit 1; shift; O="$P/build/work_audio2/sim"
gcc -O2 -g -std=gnu11 -w -Isrc/host -Isrc/dc -Isrc/dc/viewer -Isrc/reference -DCT3_COL2 -c "$P/tools/audio_check/cx_sound_test.c" -o /tmp/cxt.o || exit 1
gcc /tmp/cxt.o host.o audio.o carsound.o stage_sound.o crazyx_ref.o crazyx_obj.o game_ref.o aica_sim.o -o cxt -lm -lpthread -Wl,--unresolved-symbols=ignore-all || exit 1
for s in "$@"; do echo "== stage $s"; STAGE=$s SIM_LOG="$O/cxt_$s.txt" SIM_WAV="$O/cxt_$s.wav" timeout 100 ./cxt d . cxt 99999 999999 2>&1 | grep "TEST\|SIM\|CT3DC\|rror" | awk '!/sound 3/ || ++n<=8'; done
