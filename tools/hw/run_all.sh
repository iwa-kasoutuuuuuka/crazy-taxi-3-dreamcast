#!/bin/bash
# all scenes, 4 at a time -> ~/dc/hw/o/{case}_{scene}.*   usage: run_all.sh CASE HZ FRAMES GPU_EVERY scenes...
S="/mnt/g/Crazy Taxi 3/build/work_hw/snap"; cd ~/dc/hw; K=$1; H=$2; F=$3; G=$4; shift 4
printf "%s\n" "$@" | xargs -P 4 -I{} sh -c "timeout 1500 ./sh4sim '$S/viewer.elf' data o/${K}${H}_{} start={} frames=$F hz=$H gpu=$G case=$K > o/${K}${H}_{}.out 2>&1; tail -1 o/${K}${H}_{}.out | cut -c1-420"
