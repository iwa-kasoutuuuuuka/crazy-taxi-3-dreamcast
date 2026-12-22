#!/bin/bash
# WSL: 時間のモデル(tools/hw)で新旧を比べる。先に regress.sh base と new を走らせる。usage: hw.sh base|new FRAMES GPU_EVERY 場面...
K=$1 F=$2 G=$3; shift 3; H="/mnt/g/Crazy Taxi 3/tools/light2/hwsim"; cd ~/dc/work_look || exit 1; mkdir -p hw; [ sh4sim -nt "$H/sh4sim.c" ] || gcc -O3 -march=native -g -w "$H"/sh4sim.c "$H"/pvrmodel.c -o sh4sim -lm || exit 1
printf "%s\n" "$@" | xargs -P 3 -I{} sh -c "timeout 1500 ./sh4sim ~/dc/regress/look_$K/dc/viewer.elf ~/dc/work_look/hwdata_$K ~/dc/work_look/hw/${K}_{} start={} frames=$F hz=60 gpu=$G case=mid > ~/dc/work_look/hw/${K}_{}.out 2>&1; tail -1 ~/dc/work_look/hw/${K}_{}.out | cut -c1-300"
python3 "/mnt/g/Crazy Taxi 3/tools/hw/summary.py" ~/dc/work_look/hw $K "$@"
