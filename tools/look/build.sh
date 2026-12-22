#!/bin/bash
# WSL: look.c を、写しておいた src(build/work_look/snap)の描画部といっしょに作る
P="/mnt/g/Crazy Taxi 3"; S="${SNAP:-$P/build/work_look/snap/src}"; W=~/dc/work_look; mkdir -p $W; cd $W || exit 1
gcc -O3 -march=x86-64-v3 -std=gnu11 -w -DCT3_HOST -I"$S/host" -I"$S/dc" -I"$S/dc/render_opt" "$P/tools/look/look.c" "$S/dc/render_opt/citydraw.c" "$S/dc/scenery.c" -o ${1:-look} -lm && ls -la ${1:-look}
