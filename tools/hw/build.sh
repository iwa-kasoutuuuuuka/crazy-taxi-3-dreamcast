#!/bin/bash
# compiles the tools into ~/dc/hw (WSL)
T="/mnt/g/Crazy Taxi 3/tools/hw"; mkdir -p ~/dc/hw; cd ~/dc/hw
gcc -O3 -march=native -g -w "$T"/pvr_tool.c "$T"/pvrmodel.c -o pvr_tool -lm || exit 1
[ -f "$T"/sh4sim.c ] && { gcc -O3 -march=native -g -Wall -Wno-misleading-indentation -Wno-unused "$T"/sh4sim.c "$T"/pvrmodel.c -o sh4sim -lm || exit 1; }
exit 0
