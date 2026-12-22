#!/bin/bash
# Program + data folder -> build/disc/NAME/ct3dc.gdi (emulator, GDEMU) and NAME.cdi (CD-R, GDEMU)
# usage: disc_images.sh NAME PROGRAM.elf DATA_DIR "TITLE" [gdi] [CRASHDIGIT]      EDGE_MB=n: that many MB of zeros before the data on the CD image
P="/mnt/g/Crazy Taxi 3"; N=$1; E=$(realpath "$2"); R=$(realpath "$3"); T=$4; ONLY=$5; X=$6; W=~/dc/work_disc/img_$N; mkdir -p $W/boot $W/cd; cd $W || exit 1
[ -n "$X" ] && N=${N}_c$X; O="$P/build/disc/$N"; mkdir -p "$O"
G=$(find ~/dc/host -name genisoimage -type f -perm -u+x | head -1); H=~/dc/host; export LD_LIBRARY_PATH=$(dirname "$(find $H -name 'libpng*.so*' | head -1)")
MI=$(find ~/dc/kos/utils/makeip -name makeip -type f | head -1); SC=$(find ~/dc/kos/utils/scramble -name scramble -type f | head -1)
"$MI" -g "$T" -c HOMEBREW -b 1ST_READ.BIN -f IP.BIN > /dev/null || exit 1
~/dc/sh-elf/bin/sh-elf-objcopy -O binary "$E" boot/1ST_READ.BIN && "$SC" boot/1ST_READ.BIN cd/1ST_READ.BIN || exit 1
D=("$R"); [ -n "$X" ] && { mkdir -p x; printf "$X" > x/crash.txt; D+=(x); }
# GD-ROM: data in track 1 (KallistiOS mounts the low-density area), track 3 boots the unscrambled program
"$G" -quiet -V CT3BOOT -C 0,45000 -G IP.BIN -joliet -rock -l -o "$O/track03.iso" boot 2>/dev/null && "$G" -quiet -V CT3DC -joliet -rock -l -o "$O/track01.iso" "${D[@]}" || exit 1
n=$(( $(stat -c %s "$O/track01.iso") / 2048 )); if [ $n -ge 40000 ]; then [ "$ONLY" != gdi ] && [ -n "$MOVIES" ] || { echo "track 1 too large: $n sectors"; exit 1; }; echo "track 1 has $n sectors: no .gdi, CD-R image only"; rm -f "$O/ct3dc.gdi" "$O/track01.iso"; else
head -c $((2352*300)) /dev/zero > "$O/track02.raw"; printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"; echo "$N gdi ok, data $n sectors"
fi
[ "$ONLY" = gdi ] && exit 0
rm -f cd/0EDGE.BIN; [ -n "$EDGE_MB" ] && head -c ${EDGE_MB}M /dev/zero > cd/0EDGE.BIN
printf '%s 100\n' "$W/cd/0EDGE.BIN" "$W/cd/1ST_READ.BIN" > sort.txt        # first in the image, the data files follow = farther out
"$G" -quiet -C 0,11702 -V CT3DC -G IP.BIN -sort sort.txt -joliet -rock -l -o cd.iso $W/cd "${D[@]}" 2>/dev/null || exit 1
cp cd.iso "$P/build/work_disc/$N.iso"; echo "$N iso ok: next, on Windows: python tools/dc/make_cdi.py build/work_disc/$N.iso build/disc/$N/$N.cdi"
