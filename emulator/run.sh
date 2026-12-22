#!/bin/bash
# run.sh TAG IMAGE [SECONDS] [SHOTS]   (IMAGE relative to build/disc, forward slashes)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "G:/Crazy Taxi 3/emulator/run.ps1" -Seconds "${3:-10}" -Shots "${4:-2}" -Image "G:/Crazy Taxi 3/build/disc/$2" -Tag "$1" 2>&1 | tail -5
cd "/g/Crazy Taxi 3/emulator/work_$1"; echo "== $1"; cat result.txt; tail -c "${5:-900}" serial.txt 2>/dev/null; grep "E\[" flycast.log
