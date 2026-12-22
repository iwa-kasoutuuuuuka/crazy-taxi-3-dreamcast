#!/bin/bash
# runs one image of build_test.sh in Flycast and keeps its BENCH lines: bench.sh NAME [SECONDS] -> build/work_render/bench_NAME.txt   (Git Bash)
cd "/g/Crazy Taxi 3"; bash emulator/run.sh ropt ropt/$1/ct3dc.gdi ${2:-75} 6 1 > /dev/null; tr -d '\r\n' < emulator/work_ropt/serial.txt | grep -oE "BENCH [a-z]+ [0-9]+ cpu_us.*" | sed 's/BENCH/\nBENCH/g' | grep cpu_us | sed 's/CT3DC.*//; s/wait .*//' > build/work_render/bench_$1.txt; wc -l build/work_render/bench_$1.txt
