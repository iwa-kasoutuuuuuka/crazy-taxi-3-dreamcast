#!/bin/bash
# From Git Bash: tools/setup/hand_out.sh "build/disc/SDカードへ_N回目" [02]     program + disc -> the folder for the SD card, in the layout that the real BIOS accepts (docs/BOOT.md)
set -o pipefail      # a failed build ends here, or the program of before would be handed out
cd "$(dirname "$0")/../.." || exit 1; export MSYS_NO_PATHCONV=1; O="${1:?folder}/${2:-02}"; PY="${PY:-$TEMP/claude/ct3venv/Scripts/python}"; T=build/disc/gdemu/hand_out
[ -e "$O" ] && { echo "$O exists"; exit 1; }
TAGS=gdi wsl -d Ubuntu-24.04 -- env TAGS=gdi FINAL="$FINAL" bash "/mnt/g/Crazy Taxi 3/tools/setup/all_gdi.sh" | grep -E "^build|ok, data|rror" || exit 1
mkdir -p "$O" && "$PY" tools/dc/make_gdemu.py build/disc/gdi "$T" && "$PY" tools/dc/make_boot.py gdi "$T" "$O" && ( cd "$1" && sha256sum "${2:-02}"/* )
