#!/bin/bash
# After build_disc.sh: build/disc/NAME/ct3dc.gdi. usage: build_gdi.sh NAME LETTERS (start.txt, viewer.c main; "" = the title), several pairs allowed
P="/mnt/g/Crazy Taxi 3"; cd ~/dc/disc; M=--START-MARK----; A=$(LC_ALL=C grep -abo -m1 -- "$M" gd.iso | head -1 | cut -d: -f1); [ -n "$A" ] || { echo "no mark"; exit 1; }
[ $# = 0 ] && set -- gdi ""
while [ $# -gt 0 ]; do T=$1; L=$2; shift 2; O="$P/build/disc/$T"; mkdir -p "$O"
cp gd.iso "$O/track03.iso" && cp track01.iso track02.raw "$O/" || exit 1
[ -n "$L" ] && printf '%s' "$L" | dd of="$O/track03.iso" bs=1 seek=$A conv=notrunc 2>/dev/null
printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"
echo "$T ok, data $(( $(stat -c %s gd.iso) / 2048 )) sectors"; done
