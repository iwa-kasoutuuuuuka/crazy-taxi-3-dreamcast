#!/bin/bash
# emulator/check.sh SECONDS TAG...   runs the images side by side, one line per image: seconds, fps, music, crash
cd "$(dirname "$0")/.."; T=$1; shift
for t in "$@"; do bash emulator/run.sh $t $t/ct3dc.gdi $T ${SHOTS:-3} 300 > build/host/emu_$t.txt 2>&1 & done; wait
for t in "$@"; do S=emulator/work_$t/serial.txt; echo "$t: $(tr -d '\r\n' < $S | grep -ao 'CT3DC: [a-z][a-z] [0-9. ]*fps' | awk '{f+=$3; n++} END{printf "%d s, mean fps %.1f", n, n?f/n:0}') | $(tr -d '\r\n' < $S | grep -ao 'pvrerr [0-9]* late [0-9]* music [0-9]* held [0-9]*' | tail -1) | $(grep -ac 'exited' emulator/work_$t/result.txt) exits $(grep -a stopped emulator/work_$t/flycast.log | cut -c1-120)"; grep -a "CT3DC: no \|failed\|out of" $S; done
