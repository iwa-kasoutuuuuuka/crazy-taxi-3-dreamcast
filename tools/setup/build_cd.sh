#!/bin/bash
# From Git Bash: tools/setup/build_cd.sh OUT.cdi [GDI_DIR]     the CD-R image (MIL-CD) with everything that is in the emulator image GDI_DIR (default build/disc/gdi, made by TAGS=gdi all_gdi.sh).
# Same steps and layout as the small CDI that started on the console (docs/BOOT.md): make_gdemu.py -> make_boot.py files -> build_cdi.sh (LBA 11702, scrambled program) -> make_cdi.py. PY = python with numpy. Nothing else is written.
O="${1:?OUT.cdi}"; [ -e "$O" ] && { echo "$O exists"; exit 1; }; mkdir -p "$(dirname "$O")" || exit 1; O="$(realpath "$O")"; I="$(realpath "${2:-$(dirname "$0")/../../build/disc/gdi}")"
T="$(realpath "$(dirname "$0")/../..")"; export MSYS_NO_PATHCONV=1; PY="${PY:-$TEMP/claude/ct3venv/Scripts/python}"; W="${O%.cdi}.tmp"; mkdir "$W" || exit 1
w() { cygpath -m "$1"; }; l() { w "$1" | sed 's#^\([A-Za-z]\):#/mnt/\L\1#'; }       # the same path for Windows, for WSL
"$PY" "$(w "$T/tools/dc/make_gdemu.py")" "$(w "$I")" "$(w "$W/gd")" && "$PY" "$(w "$T/tools/dc/make_boot.py")" files "$(w "$W/gd")" "$(w "$W/f")" &&
wsl -d Ubuntu-24.04 -- bash "$(l "$T")/tools/setup/build_cdi.sh" "$(l "$W/f")" "$(l "$W/cd.iso")" && "$PY" "$(w "$T/tools/dc/make_cdi.py")" "$(w "$W/cd.iso")" "$(w "$O")"; r=$?
[ $r = 0 ] && rm -rf "$W" && ls -l "$O" || { echo "FAILED, see $W"; exit 1; }
